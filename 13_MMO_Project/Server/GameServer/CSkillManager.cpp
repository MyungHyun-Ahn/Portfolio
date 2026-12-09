#include "pch.h"
#include "IncludePacketAll.g.h"
#include "IServerPacketHandler.g.h"
#include "ServerPacketSend.g.h"
#include "IncludeDbAll.h"
#include "GameDataEnums.h"
#include "Server/GameDataAll.g.h"
#include "Tables/Common/SkillHitArea.h"
#include "CObject.h"
#include "CSkillManager.h"
#include "CCharacter.h"
#include "CMonster.h"
#include "CSector.h"
#include "CSectorGrid.h"
#include "CPlayerContents.h"
#include "CMap.h"

namespace GameServer
{
	bool CSkillManager::UseSkill(const Game::SReqSkill &request)
	{
		// 입장 대기 중에는 스킬을 쓸 수 없다. 클라이언트는 입장 완료 전에 입력을 잠그므로 잘못된 요청이다.
		if (m_owner.GetMap() == nullptr)
		{
			return false;
		}

		auto &map = *m_owner.GetMap();
		const GameData::Server::Skill::SSkillRow *const pSkill = GameData::Server::Skill::CSkillTable::Find(request.m_skillId);

		// AutoTarget의 목록은 클라이언트가 범위 판정으로 만든다. 개수를 넘거나 같은 ID가 두 번 든 목록은
		// 정상 클라이언트가 만들 수 없는 잘못된 요청이라 끊는다. 재사용 대기나 방향 같은 거절 사유보다 먼저 본다.
		if (pSkill != nullptr && pSkill->GetTargeting() == GameData::SkillTargeting::AutoTarget && !isValidTargetIds(*pSkill, request.m_targetIds))
		{
			return false;
		}

		CMonster *pTarget = nullptr;
		// 검사와 재사용 대기·이동 잠금의 시작이 같은 시각을 쓰도록 한 번만 읽는다.
		const TimePoint now = std::chrono::steady_clock::now();
		const GameData::EResultCode result = checkSkill(map, request, now, pSkill, pTarget);
		if (result != GameData::EResultCode::Success)
		{
			MHLib::utils::g_pLogger->WriteLog(MHLib::utils::ELogLevel::Debug, L"GameServer", 0, std::source_location::current(),
				L"event=skill_rejected player_id=%llu request_id=%u skill_id=%u target_id=%llu result=%u | 스킬 요청을 거절했습니다.",
				static_cast<uint64>(m_owner.GetPlayerId()), request.m_requestId, request.m_skillId, request.m_targetId,
				static_cast<uint32>(result));
			return map.SendToPlayer(m_owner.GetPlayerId(), Game::MakePacketResSkill(result, request.m_requestId, request.m_skillId, 0, 0));
		}

		// 승인. 서버의 상태(재사용 대기, 이동 잠금)를 먼저 바꾸고 알린다.
		m_readyAtBySkill[request.m_skillId] = now + std::chrono::milliseconds{pSkill->GetCooldownMs()};
		// 이동 잠금이 있는 스킬이면 시전자를 지금 자리에 세운다. 아래의 기준점이 그 자리다.
		if (pSkill->GetMoveLockMs() > 0)
		{
			m_owner.LockMove(now + std::chrono::milliseconds{pSkill->GetMoveLockMs()});
		}

		// ReqSkill의 응답은 스킬의 승인 여부이다.
		const auto origin = m_owner.GetPosition();
		const int32 originXCm = GameCoreLib::RoundToCm(origin.m_xCm);
		const int32 originYCm = GameCoreLib::RoundToCm(origin.m_yCm);
		if (!map.SendToPlayer(m_owner.GetPlayerId(), Game::MakePacketResSkill(GameData::EResultCode::Success, request.m_requestId,
			request.m_skillId, originXCm, originYCm)))
		{
			return false;
		}

		// 발동은 시전자에게 일어난 일이라 시전자의 위치를 보는 플레이어가 받는다. 빗나가도 보낸다.
		// 조준점은 대상이 있으면 대상의 좌표, 없으면 요청에 실린 값(클라이언트가 본 대상의 좌표)이다.
		int32 aimXCm = request.m_aimXCm;
		int32 aimYCm = request.m_aimYCm;
		if (pTarget != nullptr)
		{
			const auto targetPosition = pTarget->GetPosition();
			aimXCm = GameCoreLib::RoundToCm(targetPosition.m_xCm);
			aimYCm = GameCoreLib::RoundToCm(targetPosition.m_yCm);
		}
		map.SendToPlayersInView(origin, Game::MakePacketNotiSkill(static_cast<uint64>(m_owner.GetNetEntityId()), request.m_skillId,
			originXCm, originYCm, aimXCm, aimYCm), m_owner.GetPlayerId());

		// 맞을 대상을 정한다. Target은 검사에서 찾은 대상 하나(없으면 빗나감), AutoTarget은 요청 목록에서 범위 안의 대상이다.
		std::vector<CMonster *> targets;
		if (pSkill->GetTargeting() == GameData::SkillTargeting::AutoTarget)
		{
			targets = findAutoTargets(map, *pSkill, request);
		}
		else if (pTarget != nullptr)
		{
			targets.push_back(pTarget);
		}

		MHLib::utils::g_pLogger->WriteLog(MHLib::utils::ELogLevel::Debug, L"GameServer", 0, std::source_location::current(),
			L"event=skill_used player_id=%llu request_id=%u skill_id=%u target_id=%llu hit_count=%zu | 스킬을 사용했습니다.",
			static_cast<uint64>(m_owner.GetPlayerId()), request.m_requestId, request.m_skillId, request.m_targetId, targets.size());

		if (!targets.empty())
		{
			applyHits(map, *pSkill, request.m_requestId, targets);
		}
		return true;
	}

	GameData::EResultCode CSkillManager::checkSkill(CMap &map, const Game::SReqSkill &request, TimePoint now,
		const GameData::Server::Skill::SSkillRow *pSkill, CMonster *&outpTarget) const
	{
		using GameData::EResultCode;
		using GameData::Server::GameCheck::CGameCheckKeyTable;

		outpTarget = nullptr;
		if (pSkill == nullptr)
		{
			return EResultCode::UnknownSkill;
		}

		// 논타겟팅과 시전 시간은 이후 단계에서 연다. 그때까지의 임시 거절이라 사유를 나누지 않는다.
		if (pSkill->GetTargeting() == GameData::SkillTargeting::NonTarget || pSkill->GetCastTimeMs() != 0)
		{
			return EResultCode::Rejected;
		}

		// 재사용 대기: 클라이언트는 요청을 보낸 때부터, 서버는 승인한 때부터 잰다. 그 차이만큼은 봐준다.
		const auto readyAt = m_readyAtBySkill.find(request.m_skillId);
		const std::chrono::milliseconds cooldownTolerance{CGameCheckKeyTable::GetSkillCooldownToleranceMs()};
		if (readyAt != m_readyAtBySkill.end() && now + cooldownTolerance < readyAt->second)
		{
			return EResultCode::SkillCooldown;
		}

		// AutoTarget은 조준점으로 범위의 방향을 정한다. 조준점이 시전자의 서버 좌표와 같으면 방향이 없어 거절한다.
		// 클라이언트가 본 자기 위치와 서버 좌표는 다를 수 있어 정상 클라이언트도 보낼 수 있으므로 끊지 않는다.
		// 목록의 대상은 여기서 보지 않는다. 범위 밖의 대상은 승인한 뒤 그 대상만 뺀다.
		if (pSkill->GetTargeting() == GameData::SkillTargeting::AutoTarget)
		{
			const GameCoreLib::SCoord2D aim{static_cast<double>(request.m_aimXCm), static_cast<double>(request.m_aimYCm)};
			if (!GameData::MakeSkillHitArea(*pSkill, m_owner.GetPosition(), aim).has_value())
			{
				return EResultCode::Rejected;
			}
			// 조준점에 놓는 범위(Point)는 조준점이 사거리 안이어야 한다. 시전자의 서버 좌표가 클라이언트가 본 위치와 다를 수 있어 허용 오차를 둔다.
			const double reachToleranceCm = static_cast<double>(CGameCheckKeyTable::GetSkillRangeToleranceCm());
			if (pSkill->GetAreaAnchor() == GameData::SkillAreaAnchor::Point &&
				!GameCoreLib::IsInCircle(m_owner.GetPosition(), static_cast<double>(pSkill->GetCastRangeCm()), aim, reachToleranceCm))
			{
				return EResultCode::SkillOutOfRange;
			}
			return EResultCode::Success;
		}

		// Target: 대상이 살아 있는 몬스터이면 사거리 안이어야 한다. 몸이 사거리에 걸치면 닿는다.
		// 대상이 맵에 없으면(방금 죽은 몬스터 등) 거절하지 않는다. 승인하고 빗나간다.
		outpTarget = findTarget(map, static_cast<NetEntityId>(request.m_targetId));
		if (outpTarget != nullptr)
		{
			const double reachToleranceCm = static_cast<double>(CGameCheckKeyTable::GetSkillRangeToleranceCm());
			if (!GameCoreLib::IsInCircle(m_owner.GetPosition(), static_cast<double>(pSkill->GetCastRangeCm()), outpTarget->GetPosition(),
				static_cast<double>(outpTarget->GetHitRadiusCm()) + reachToleranceCm))
			{
				return EResultCode::SkillOutOfRange;
			}
		}

		return EResultCode::Success;
	}

	CMonster *CSkillManager::findTarget(CMap &map, NetEntityId targetId) const
	{
		// 지금 피해를 받는 것은 몬스터뿐이다.
		CObject *const pObject = map.FindObject(targetId);
		if (pObject == nullptr || pObject->GetObjectType() != GameData::EObjectType::Monster)
		{
			return nullptr;
		}

		// 보이지 않는 객체는 때릴 수 없다. 시전자에게는 맵에 없는 대상과 같다.
		CMonster *const pMonster = static_cast<CMonster *>(pObject);
		if (pMonster->IsDead() || !map.IsInView(m_owner.GetPosition(), pMonster->GetPosition()))
		{
			return nullptr;
		}

		return pMonster;
	}

	std::vector<CMonster *> CSkillManager::findAutoTargets(CMap &map, const GameData::Server::Skill::SSkillRow &skill,
		const Game::SReqSkill &request) const
	{
		using GameData::Server::GameCheck::CGameCheckKeyTable;

		// 검사(checkSkill)가 같은 시전자 좌표와 조준점으로 범위가 만들어지는 것을 확인했다.
		const GameCoreLib::SCoord2D aim{static_cast<double>(request.m_aimXCm), static_cast<double>(request.m_aimYCm)};
		const GameCoreLib::SHitArea area = *GameData::MakeSkillHitArea(skill, m_owner.GetPosition(), aim);
		const double reachToleranceCm = static_cast<double>(CGameCheckKeyTable::GetSkillRangeToleranceCm());

		std::vector<CMonster *> targets;
		targets.reserve(request.m_targetIds.size());
		for (const uint64 targetId : request.m_targetIds)
		{
			// 보이지 않거나 죽었거나 범위 밖인 대상은 그 대상만 뺀다. 몸이 범위에 걸치면 맞는다.
			CMonster *const pTarget = findTarget(map, static_cast<NetEntityId>(targetId));
			if (pTarget != nullptr && GameCoreLib::IsInHitArea(area, pTarget->GetPosition(),
				static_cast<double>(pTarget->GetHitRadiusCm()) + reachToleranceCm))
			{
				targets.push_back(pTarget);
			}
		}
		return targets;
	}

	bool CSkillManager::isValidTargetIds(const GameData::Server::Skill::SSkillRow &skill, const std::vector<uint64> &targetIds) noexcept
	{
		if (targetIds.size() > skill.GetMaxTargetCount())
		{
			return false;
		}

		// 목록은 MaxTargetCount(패킷 상한 32) 이하라 모든 쌍을 봐도 된다.
		for (size_t first = 0; first < targetIds.size(); ++first)
		{
			for (size_t second = first + 1; second < targetIds.size(); ++second)
			{
				if (targetIds[first] == targetIds[second])
				{
					return false;
				}
			}
		}
		return true;
	}

	void CSkillManager::applyHits(CMap &map, const GameData::Server::Skill::SSkillRow &skill, uint32 requestId,
		const std::vector<CMonster *> &targets)
	{
		const uint32 attack = static_cast<uint32>(m_owner.GetRecord().m_attack);
		const uint64 casterId = static_cast<uint64>(m_owner.GetNetEntityId());

		// 1. 모든 대상에게 피해를 준다. 통지에 실을 내용은 대상과 같은 순서로 둔다.
		std::vector<Game::SSkillHit> hits(targets.size());
		for (size_t index = 0; index < targets.size(); ++index)
		{
			CMonster *const pTarget = targets[index];
			hits[index].m_targetId = static_cast<uint64>(pTarget->GetNetEntityId());
			hits[index].m_damage = GameCoreLib::CalculateDamage(attack, skill.GetDamagePercent(), pTarget->GetDefense());
			hits[index].m_hp = pTarget->ApplyDamage(hits[index].m_damage);
		}

		// 2. 피해는 대상에게 일어난 일이라 대상의 위치를 보는 플레이어가 받는다. 시전자도 대상을 보고 있으면 받는다.
		//    같은 섹터에서 맞은 대상은 패킷 하나로 묶는다. 두 섹터를 모두 보는 플레이어는 둘을 받고, 담긴 대상은 겹치지 않는다.
		std::vector<bool> notified(targets.size());
		for (size_t first = 0; first < targets.size(); ++first)
		{
			if (notified[first])
			{
				continue;
			}

			const auto sectorPosition = targets[first]->GetPosition();
			std::vector<Game::SSkillHit> sectorHits;
			for (size_t index = first; index < targets.size(); ++index)
			{
				if (!notified[index] && map.IsSameSector(sectorPosition, targets[index]->GetPosition()))
				{
					sectorHits.push_back(hits[index]);
					notified[index] = true;
				}
			}
			map.SendToPlayersInView(sectorPosition, Game::MakePacketNotiSkillHit(casterId, requestId, skill.GetSkillId(), sectorHits));
		}

		// 3. 체력이 0이 된 대상은 죽는다. 피해 통지를 모두 보낸 뒤라 보는 플레이어는 hp 0을 퇴장보다 먼저 받는다.
		//    리스폰을 예약하고 맵에서 빼서 퇴장을 알린다. 같은 프레임의 뒤따르는 요청은 이 대상을 찾지 못한다.
		//    뺀 뒤에는 대상이 소멸할 수 있으므로 더 쓰지 않는다.
		for (size_t index = 0; index < targets.size(); ++index)
		{
			if (hits[index].m_hp == 0)
			{
				targets[index]->OnDeath();
				map.LeaveObject(static_cast<NetEntityId>(hits[index].m_targetId));
			}
		}
	}
}
