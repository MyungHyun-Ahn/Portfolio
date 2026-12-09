#include "pch.h"
#include "IncludePacketAll.g.h"
#include "IServerPacketHandler.g.h"
#include "ServerPacketSend.g.h"
#include "IncludeDbAll.h"
#include "GameDataEnums.h"
#include "Server/GameDataAll.g.h"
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
		const GameData::Server::Skill::SSkillRow *pSkill = nullptr;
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

		MHLib::utils::g_pLogger->WriteLog(MHLib::utils::ELogLevel::Debug, L"GameServer", 0, std::source_location::current(),
			L"event=skill_used player_id=%llu request_id=%u skill_id=%u target_id=%llu hit=%d | 스킬을 사용했습니다.",
			static_cast<uint64>(m_owner.GetPlayerId()), request.m_requestId, request.m_skillId, request.m_targetId,
			pTarget != nullptr ? 1 : 0);

		if (pTarget != nullptr)
		{
			applyHits(map, *pSkill, request.m_requestId, {pTarget});
		}
		return true;
	}

	GameData::EResultCode CSkillManager::checkSkill(CMap &map, const Game::SReqSkill &request, TimePoint now,
		const GameData::Server::Skill::SSkillRow *&outpSkill, CMonster *&outpTarget) const
	{
		using GameData::EResultCode;
		using GameData::Server::GameCheck::CGameCheckKeyTable;

		outpSkill = GameData::Server::Skill::CSkillTable::Find(request.m_skillId);
		outpTarget = nullptr;
		if (outpSkill == nullptr)
		{
			return EResultCode::UnknownSkill;
		}

		// 다른 판정 방식과 시전 시간은 이후 단계에서 연다. 그때까지의 임시 거절이라 사유를 나누지 않는다.
		if (outpSkill->GetTargeting() != GameData::SkillTargeting::Target || outpSkill->GetCastTimeMs() != 0)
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

		// 대상이 살아 있는 몬스터이면 사거리 안이어야 한다. 몸이 사거리에 걸치면 닿는다.
		// 대상이 맵에 없으면(방금 죽은 몬스터 등) 거절하지 않는다. 승인하고 빗나간다.
		outpTarget = findTarget(map, static_cast<NetEntityId>(request.m_targetId));
		if (outpTarget != nullptr)
		{
			const double reachToleranceCm = static_cast<double>(CGameCheckKeyTable::GetSkillRangeToleranceCm());
			if (!GameCoreLib::IsInCircle(m_owner.GetPosition(), static_cast<double>(outpSkill->GetCastRangeCm()), outpTarget->GetPosition(),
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

	void CSkillManager::applyHits(CMap &map, const GameData::Server::Skill::SSkillRow &skill, uint32 requestId,
		const std::vector<CMonster *> &targets)
	{
		const uint32 attack = static_cast<uint32>(m_owner.GetRecord().m_attack);
		const uint64 casterId = static_cast<uint64>(m_owner.GetNetEntityId());
		for (CMonster *const pTarget : targets)
		{
			// 1. 피해를 준다.
			const uint32 damage = GameCoreLib::CalculateDamage(attack, skill.GetDamagePercent(), pTarget->GetDefense());
			const uint32 hp = pTarget->ApplyDamage(damage);

			// 2. 피해는 대상에게 일어난 일이라 대상의 위치를 보는 플레이어가 받는다. 시전자도 대상을 보고 있으면 받는다.
			Game::SSkillHit hit;
			hit.m_targetId = static_cast<uint64>(pTarget->GetNetEntityId());
			hit.m_damage = damage;
			hit.m_hp = hp;
			map.SendToPlayersInView(pTarget->GetPosition(), Game::MakePacketNotiSkillHit(casterId, requestId, skill.GetSkillId(), {hit}));

			// 3. 체력이 0이 된 대상은 죽는다. 리스폰을 예약하고 맵에서 빼서 보는 플레이어에게 퇴장을 알린다.
			//    같은 프레임의 뒤따르는 요청은 이 대상을 찾지 못한다. 뺀 뒤에는 대상이 소멸할 수 있으므로 더 쓰지 않는다.
			if (hp == 0)
			{
				pTarget->OnDeath();
				map.LeaveObject(pTarget->GetNetEntityId());
			}
		}
	}
}
