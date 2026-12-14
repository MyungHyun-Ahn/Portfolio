#include "pch.h"
#include "Object/CObject.h"
#include "Object/Component/CTriggerComponent.h"
#include "Object/SkillObject/CAreaEffect.h"
#include "Object/SkillObject/CProjectile.h"
#include "Skill/CSkillManager.h"
#include "Object/Character/CCharacter.h"
#include "Object/Monster/CMonster.h"
#include "Map/Sector/CSector.h"
#include "Map/Sector/CSectorGrid.h"
#include "Contents/CPlayerContents.h"
#include "Map/CMap.h"

namespace GameServer::Skill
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
		if (pSkill != nullptr && pSkill->GetTargeting() == GameData::SkillTargeting::AutoTarget &&
			!isValidTargetIds(*pSkill, request.m_targetIds))
		{
			return false;
		}

		// 검사와 재사용 대기·이동 잠금·시전의 시작이 같은 시각을 쓰도록 한 번만 읽는다.
		const TimePoint now = std::chrono::steady_clock::now();
		const GameData::EResultCode result = checkSkill(request, now, pSkill);
		if (result != GameData::EResultCode::Success)
		{
			MHLib::utils::g_pLogger->WriteLog(MHLib::utils::ELogLevel::Debug, L"GameServer", 0, std::source_location::current(),
				L"event=skill_rejected player_id=%llu request_id=%u skill_id=%u target_id=%llu result=%u | 스킬 요청을 거절했습니다.",
				static_cast<uint64>(m_owner.GetPlayerId()), request.m_requestId, request.m_skillId, request.m_targetId,
				static_cast<uint32>(result));
			return map.SendToPlayer(m_owner.GetPlayerId(), Game::MakePacketResSkill(result, request.m_requestId, request.m_skillId, 0, 0));
		}

		// 검사를 통과했는데 시전 중이면 허용 오차 안에 끝날 시전이다(checkSkill). 그 시전을 먼저 발동한 뒤 새 스킬을 승인한다.
		// 거절되는 요청은 여기까지 오지 않으므로 진행 중인 시전의 발동 시각을 바꾸지 않는다.
		if (m_cast.has_value())
		{
			completeCast();
		}

		// 승인. 서버의 상태(재사용 대기, 이동 잠금)를 먼저 바꾸고 알린다.
		m_readyAtBySkill[request.m_skillId] = now + std::chrono::milliseconds{pSkill->GetCooldownMs()};
		// 이동 잠금이 있는 스킬이면 시전자를 지금 자리에 세운다. 아래의 기준점이 그 자리다.
		if (pSkill->GetMoveLockMs() > 0)
		{
			m_owner.LockMove(now + std::chrono::milliseconds{pSkill->GetMoveLockMs()});
		}

		// ReqSkill의 응답은 스킬의 승인 여부이다. 기준점은 지금 시전자의 서버 좌표이고 발동까지 고정한다.
		const auto origin = m_owner.GetPosition();
		const int32 originXCm = GameCoreLib::Math::RoundToCm(origin.m_xCm);
		const int32 originYCm = GameCoreLib::Math::RoundToCm(origin.m_yCm);
		if (!map.SendToPlayer(m_owner.GetPlayerId(), Game::MakePacketResSkill(GameData::EResultCode::Success, request.m_requestId,
			request.m_skillId, originXCm, originYCm)))
		{
			return false;
		}

		// 시전 시간이 없으면 바로 발동한다.
		if (pSkill->GetCastTimeMs() == 0)
		{
			activate(*pSkill, request, origin);
			return true;
		}

		// 시전을 시작한다. 시전자를 보는 플레이어가 시전 동작과 범위 예고를 그리도록 알린다. 본인은 요청한 때부터 스스로 그린다.
		// 발동은 끝나는 시각이 지난 프레임에 OnUpdate가 한다.
		map.SendToPlayersInView(origin, Game::MakePacketNotiSkillCast(static_cast<uint64>(m_owner.GetNetEntityId()), request.m_skillId,
			originXCm, originYCm, request.m_aimXCm, request.m_aimYCm), m_owner.GetPlayerId());
		m_cast = SCast{request, pSkill, now + std::chrono::milliseconds{pSkill->GetCastTimeMs()}, origin};
		return true;
	}

	void CSkillManager::OnUpdate(double tickSeconds)
	{
		// 캐스팅 시간이 다 되었다면, 스킬을 발동한다.
		if (m_cast.has_value() && m_cast->m_endsAt <= std::chrono::steady_clock::now())
		{
			completeCast();
		}

		// 발동 뒤에 갱신하므로 방금 놓은 지속 범위도 이 프레임에 첫 틱이 난다.
		updateAreaEffects();
		// 발동 뒤에 갱신하므로 방금 쏜 투사체도 이 프레임에 한 스텝 나간다. 플레이어가 이동 요청을 받은 프레임에 한 스텝 걷는 것과 같다.
		updateProjectiles(tickSeconds);
	}

	void CSkillManager::CancelCast() noexcept
	{
		m_cast.reset();
	}

	void CSkillManager::RemoveSkillObjects()
	{
		// 놓은 것이 있으면 소유 객체가 맵에 있다. 입장 대기 중인 플레이어는 스킬을 쓸 수 없어 목록이 비어 있다.
		for (const auto &spAreaEffect : m_areaEffects)
		{
			m_owner.GetMap()->LeaveObject(spAreaEffect->GetNetEntityId());
		}
		for (const auto &spProjectile : m_projectiles)
		{
			m_owner.GetMap()->LeaveObject(spProjectile->GetNetEntityId());
		}

		m_areaEffects.clear();
		m_projectiles.clear();
	}

	GameData::EResultCode CSkillManager::checkSkill(const Game::SReqSkill &request, TimePoint now,
		const GameData::Server::Skill::SSkillRow *pSkill) const
	{
		using GameData::EResultCode;
		using GameData::Server::GameCheck::CGameCheckKeyTable;

		if (pSkill == nullptr)
		{
			return EResultCode::UnknownSkill;
		}

		// 시전 중에는 다른 스킬을 쓸 수 없다. 클라이언트는 요청을 보낸 때부터, 서버는 승인한 때부터 시전을 재므로
		// 서버의 시전이 조금 늦게 끝난다. 허용 오차 안에 끝날 시전은 시전 중으로 보지 않는다(승인하면 UseSkill이 먼저 발동한다).
		const std::chrono::milliseconds castTolerance{CGameCheckKeyTable::GetSkillCastToleranceMs()};
		if (m_cast.has_value() && now + castTolerance < m_cast->m_endsAt)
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

		const double reachToleranceCm = static_cast<double>(CGameCheckKeyTable::GetSkillRangeToleranceCm());

		// 범위 스킬(AutoTarget, NonTarget 즉발) 중 방향이 필요한 모양(부채꼴, 직사각형)은 조준점으로 방향을 정한다.
		// 조준점이 시전자의 서버 좌표와 같으면 방향이 없어 거절한다. 원은 방향이 없어 같은 좌표여도 된다.
		// 클라이언트가 본 자기 위치와 서버 좌표는 다를 수 있어 정상 클라이언트도 보낼 수 있으므로 끊지 않는다.
		// 맞을 대상은 여기서 보지 않는다. 발동할 때 AutoTarget은 목록에서 범위 밖의 대상만 빼고, NonTarget은 범위 안을 찾는다.
		if (pSkill->GetTargeting() != GameData::SkillTargeting::Target)
		{
			const GameCoreLib::Math::SCoord2D aim{static_cast<double>(request.m_aimXCm), static_cast<double>(request.m_aimYCm)};

			// 투사체는 모양이 없다. 시전자 → 조준점 방향으로 날아가므로 방향만 있으면 된다. 조준점의 거리는 쓰지 않는다.
			if (pSkill->GetProjectileSpeedCmPerSec() != 0)
			{
				return GameCoreLib::Combat::FindDirection(m_owner.GetPosition(), aim).has_value() ? EResultCode::Success : EResultCode::Rejected;
			}

			if (!GameData::MakeSkillHitArea(*pSkill, m_owner.GetPosition(), aim).has_value())
			{
				return EResultCode::Rejected;
			}

			// 조준점에 놓는 범위(Point)는 조준점이 사거리 안이어야 한다. 시전자의 서버 좌표가 클라이언트가 본 위치와 다를 수 있어 허용 오차를 둔다.
			if (pSkill->GetAreaAnchor() == GameData::SkillAreaAnchor::Point &&
				!GameCoreLib::Combat::IsInCircle(m_owner.GetPosition(), static_cast<double>(pSkill->GetCastRangeCm()), aim, reachToleranceCm))
			{
				return EResultCode::SkillOutOfRange;
			}

			return EResultCode::Success;
		}

		// Target: 대상이 살아 있는 몬스터이면 사거리 안이어야 한다. 몸이 사거리에 걸치면 닿는다.
		// 대상이 맵에 없으면(방금 죽은 몬스터 등) 거절하지 않는다. 승인하고 빗나간다. 맞을지는 발동할 때 다시 본다.
		const Object::Monster::CMonster *const pTarget = findTarget(static_cast<NetEntityId>(request.m_targetId));
		if (pTarget != nullptr && !GameCoreLib::Combat::IsInCircle(m_owner.GetPosition(), static_cast<double>(pSkill->GetCastRangeCm()),
			pTarget->GetPosition(), static_cast<double>(pTarget->GetHitRadiusCm()) + reachToleranceCm))
		{
			return EResultCode::SkillOutOfRange;
		}

		return EResultCode::Success;
	}

	void CSkillManager::completeCast()
	{
		// 비운 뒤에 발동한다. 발동 중에는 시전 중이 아니다.
		const SCast cast = std::move(*m_cast);
		m_cast.reset();
		activate(*cast.m_pSkill, cast.m_request, cast.m_origin);
	}

	void CSkillManager::activate(const GameData::Server::Skill::SSkillRow &skill, const Game::SReqSkill &request,
		GameCoreLib::Math::SCoord2D origin)
	{
		auto &map = *m_owner.GetMap();

		// 맞을 대상을 지금 상태로 다시 찾는다. 시전하는 동안 죽거나 사라진 대상은 빗나간다.
		// - Target: 대상이 보이고 살아 있으며 기준점에서 사거리 안이면 맞는다.
		// - AutoTarget: 요청 목록에서 기준점에 놓은 범위 안의 대상만 맞는다.
		// - NonTarget 즉발: 범위 안의 대상을 찾는다. 지속 범위와 투사체는 여기서 찾지 않고 아래에서 객체를 만든다.
		std::vector<Object::Monster::CMonster *> targets;
		Object::Monster::CMonster *pTarget = nullptr;
		if (skill.GetTargeting() == GameData::SkillTargeting::AutoTarget)
		{
			targets = findAutoTargets(skill, request, origin);
		}
		else if (skill.GetTargeting() == GameData::SkillTargeting::NonTarget)
		{
			if (skill.GetDurationMs() == 0 && skill.GetProjectileSpeedCmPerSec() == 0)
			{
				targets = findAreaTargets(skill, request, origin);
			}
		}
		else
		{
			const double reachToleranceCm =
				static_cast<double>(GameData::Server::GameCheck::CGameCheckKeyTable::GetSkillRangeToleranceCm());
			pTarget = findTarget(static_cast<NetEntityId>(request.m_targetId));
			if (pTarget != nullptr && GameCoreLib::Combat::IsInCircle(origin, static_cast<double>(skill.GetCastRangeCm()), pTarget->GetPosition(),
				static_cast<double>(pTarget->GetHitRadiusCm()) + reachToleranceCm))
			{
				targets.push_back(pTarget);
			}
		}

		// 발동은 시전자에게 일어난 일이라 시전자의 위치를 보는 플레이어가 받는다. 빗나가도 보낸다. 기준점은 고정한 값이다.
		// 조준점은 Target의 대상이 있으면 대상의 좌표, 없으면 요청에 실린 값(클라이언트가 본 대상의 좌표)이다.
		int32 aimXCm = request.m_aimXCm;
		int32 aimYCm = request.m_aimYCm;
		if (pTarget != nullptr)
		{
			const auto targetPosition = pTarget->GetPosition();
			aimXCm = GameCoreLib::Math::RoundToCm(targetPosition.m_xCm);
			aimYCm = GameCoreLib::Math::RoundToCm(targetPosition.m_yCm);
		}

		map.SendToPlayersInView(m_owner.GetPosition(), Game::MakePacketNotiSkill(static_cast<uint64>(m_owner.GetNetEntityId()),
			request.m_skillId, GameCoreLib::Math::RoundToCm(origin.m_xCm), GameCoreLib::Math::RoundToCm(origin.m_yCm), aimXCm, aimYCm),
			m_owner.GetPlayerId());

		MHLib::utils::g_pLogger->WriteLog(MHLib::utils::ELogLevel::Debug, L"GameServer", 0, std::source_location::current(),
			L"event=skill_used player_id=%llu request_id=%u skill_id=%u target_id=%llu hit_count=%zu | 스킬을 사용했습니다.",
			static_cast<uint64>(m_owner.GetPlayerId()), request.m_requestId, request.m_skillId, request.m_targetId, targets.size());

		// 지속 범위는 발동한 자리에 장판을 놓는다. 피해는 장판의 틱이 준다.
		if (skill.GetDurationMs() > 0)
		{
			enterAreaEffect(skill, request, origin);
			return;
		}

		// 투사체는 기준점에서 쏜다. 피해는 날아가며 맞은 대상에게 준다.
		if (skill.GetProjectileSpeedCmPerSec() > 0)
		{
			enterProjectile(skill, request, origin);
			return;
		}

		if (!targets.empty())
		{
			applyHits(skill, request.m_requestId, targets);
		}
	}

	void CSkillManager::enterAreaEffect(const GameData::Server::Skill::SSkillRow &skill, const Game::SReqSkill &request,
		GameCoreLib::Math::SCoord2D origin)
	{
		auto &map = *m_owner.GetMap();

		// 검사(checkSkill)가 승인할 때의 시전자 좌표(= origin)와 조준점으로 범위가 만들어지는 것을 확인했다.
		const GameCoreLib::Math::SCoord2D aim{static_cast<double>(request.m_aimXCm), static_cast<double>(request.m_aimYCm)};
		const GameCoreLib::Combat::SHitArea area = *GameData::MakeSkillHitArea(skill, origin, aim);
		auto spAreaEffect = std::make_shared<Object::SkillObject::CAreaEffect>(skill, area, m_owner.GetNetEntityId(), request.m_requestId,
			request.m_aimXCm, request.m_aimYCm, std::chrono::steady_clock::now());

		// 섹터에 등록하고 그 자리를 보는 플레이어에게 알린다. 객체라서 놓은 시전자도 받는다.
		if (!map.EnterObject(spAreaEffect, std::nullopt))
		{
			return;
		}
		m_areaEffects.push_back(std::move(spAreaEffect));
	}

	void CSkillManager::updateAreaEffects()
	{
		// 놓은 것이 있으면 소유 객체가 맵에 있다. 입장 대기 중인 플레이어는 목록이 비어 있어 맵을 찾지 않는다.
		if (m_areaEffects.empty())
		{
			return;
		}

		auto &map = *m_owner.GetMap();
		const TimePoint now = std::chrono::steady_clock::now();
		for (size_t index = 0; index < m_areaEffects.size();)
		{
			Object::SkillObject::CAreaEffect &areaEffect = *m_areaEffects[index];

			// 1. 끝난 장판은 틱보다 먼저 본다. 끝나는 시각에는 피해 없이 사라진다(지속 5초, 틱 1초면 0~4초에 5번).
			if (areaEffect.GetEndsAt() <= now)
			{
				map.LeaveObject(areaEffect.GetNetEntityId());
				m_areaEffects.erase(m_areaEffects.begin() + static_cast<std::ptrdiff_t>(index));
				continue;
			}

			// 2. 겹침을 갱신한다. 틱 시각이 지났으면 지금 겹친 몬스터에게 순회 순서대로 MaxTargetCount까지 피해를 준다.
			//    방금 갱신한 겹침은 이 프레임의 살아 있는 몬스터라 모두 찾는다.
			areaEffect.GetTrigger().Update(map);
			if (areaEffect.ConsumeTick(now))
			{
				const auto &skill = areaEffect.GetSkill();
				std::vector<Object::Monster::CMonster *> targets;
				for (const NetEntityId targetId : areaEffect.GetTrigger().GetOverlaps())
				{
					if (targets.size() == skill.GetMaxTargetCount())
					{
						break;
					}
					targets.push_back(static_cast<Object::Monster::CMonster *>(map.FindObject(targetId)));
				}
				if (!targets.empty())
				{
					applyHits(skill, areaEffect.GetRequestId(), targets);
				}
			}
			++index;
		}
	}

	void CSkillManager::enterProjectile(const GameData::Server::Skill::SSkillRow &skill, const Game::SReqSkill &request,
		GameCoreLib::Math::SCoord2D origin)
	{
		auto &map = *m_owner.GetMap();

		// 검사(checkSkill)가 승인할 때의 시전자 좌표(= origin)와 조준점으로 방향이 있는 것을 확인했다.
		const GameCoreLib::Math::SCoord2D aim{static_cast<double>(request.m_aimXCm), static_cast<double>(request.m_aimYCm)};
		const GameCoreLib::Math::SCoord2D direction = *GameCoreLib::Combat::FindDirection(origin, aim);
		const GameCoreLib::Math::SCoord2D destination =
			map.ClipRayToBounds(origin, direction, static_cast<double>(skill.GetProjectileRangeCm()));
		auto spProjectile = std::make_shared<Object::SkillObject::CProjectile>(skill, origin, m_owner.GetNetEntityId(), request.m_requestId);

		// 맵에 넣기 전에 목적지를 줘서 스폰 통지에 이동 상태가 함께 간다. 받는 쪽은 주변 캐릭터처럼 시뮬레이션한다.
		spProjectile->StartMove(destination);
		if (!map.EnterObject(spProjectile, std::nullopt))
		{
			return;
		}
		m_projectiles.push_back(std::move(spProjectile));
	}

	void CSkillManager::updateProjectiles(double tickSeconds)
	{
		// 쏜 것이 있으면 소유 객체가 맵에 있다. 입장 대기 중인 플레이어는 목록이 비어 있어 맵을 찾지 않는다.
		if (m_projectiles.empty())
		{
			return;
		}

		auto &map = *m_owner.GetMap();
		for (size_t index = 0; index < m_projectiles.size();)
		{
			Object::SkillObject::CProjectile &projectile = *m_projectiles[index];

			// 1. 한 스텝 움직인다. 섹터는 맞히기 뒤에 옮긴다.
			const GameCoreLib::Math::SCoord2D oldPosition = projectile.GetPosition();
			projectile.OnUpdate(tickSeconds);

			// 2. 이번 스텝에 지나간 구간(캡슐)으로 겹침을 갱신하고, 새로 들어온 대상을 맞힌다.
			//    지금 위치의 원으로 보면 한 프레임에 몸보다 멀리 나가는 빠른 투사체가 대상을 건너뛴다.
			//    트리거는 몬스터만 찾으므로 투사체가 아직 이전 섹터에 등록돼 있어도 된다.
			const auto &skill = projectile.GetSkill();
			const GameCoreLib::Combat::SHitArea segment = GameCoreLib::Combat::MakeCapsuleArea(oldPosition, projectile.GetPosition(),
				static_cast<double>(skill.GetProjectileRadiusCm()));
			projectile.GetTrigger().SetArea(segment);
			projectile.GetTrigger().Update(map);
			hitEnteredTargets(projectile, segment);

			// 3. 관통 수를 다 썼으면 섹터를 옮기지 않고 뺀다. 퇴장은 등록된 이전 섹터를 보는 플레이어가 피해 통지 뒤에 받는다.
			//    먼저 옮기면 맞은 자리를 지나친 섹터만 보는 플레이어가 스폰과 퇴장을 한꺼번에 받는다.
			//    아니면 섹터가 바뀌었을 때 옮기고, 목적지(사거리 끝이나 맵 경계)에 닿았으면 뺀다. 목적지가 맵 안이라 움직인 좌표도 맵 안이고,
			//    섹터를 먼저 옮겼으므로 목적지를 보는 플레이어가 퇴장을 받는다.
			const bool isExhausted = projectile.GetRemainingHitCount() == 0;
			if (!isExhausted)
			{
				map.UpdateObjectSector(projectile, oldPosition);
			}

			if (isExhausted || !projectile.GetDestination().has_value())
			{
				map.LeaveObject(projectile.GetNetEntityId());
				m_projectiles.erase(m_projectiles.begin() + static_cast<std::ptrdiff_t>(index));
				continue;
			}
			++index;
		}
	}

	void CSkillManager::hitEnteredTargets(Object::SkillObject::CProjectile &projectile, const GameCoreLib::Combat::SHitArea &segment)
	{
		const NetEntityIdVec enteredIds = projectile.TakeEnteredIds();
		if (enteredIds.empty())
		{
			return;
		}

		// 방금 갱신한 겹침은 이 프레임의 살아 있는 몬스터라 모두 찾는다.
		const auto &map = *m_owner.GetMap();
		std::vector<Object::Monster::CMonster *> targets;
		targets.reserve(enteredIds.size());
		for (const NetEntityId targetId : enteredIds)
		{
			targets.push_back(static_cast<Object::Monster::CMonster *>(map.FindObject(targetId)));
		}

		// 트리거는 섹터 순회 순서로 알린다. 투사체는 몸에 먼저 닿는 대상부터 맞아야 하므로 구간 시작점에서 처음 닿는 지점까지의
		// 거리로 고른다. 중심 거리로 고르면 몸이 큰 옆의 대상이 경로 위에서 먼저 닿은 대상보다 앞설 수 있다.
		// 관통 수가 남은 수보다 많이 들어왔으면 먼저 닿은 쪽만 맞힌다.
		std::sort(targets.begin(), targets.end(), [&segment](const Object::Monster::CMonster *pLeft, const Object::Monster::CMonster *pRight)
			{
				const double leftCm = GameCoreLib::Combat::GetCapsuleContactDistance(segment, pLeft->GetPosition(),
					static_cast<double>(pLeft->GetHitRadiusCm()));
				const double rightCm = GameCoreLib::Combat::GetCapsuleContactDistance(segment, pRight->GetPosition(),
					static_cast<double>(pRight->GetHitRadiusCm()));
				return leftCm < rightCm;
			});
		if (targets.size() > projectile.GetRemainingHitCount())
		{
			targets.resize(projectile.GetRemainingHitCount());
		}

		projectile.ConsumeHits(static_cast<uint32>(targets.size()));
		applyHits(projectile.GetSkill(), projectile.GetRequestId(), targets);
	}

	Object::Monster::CMonster *CSkillManager::findTarget(NetEntityId targetId) const
	{
		const auto &map = *m_owner.GetMap();

		// 지금 피해를 받는 것은 몬스터뿐이다.
		Object::CObject *const pObject = map.FindObject(targetId);
		if (pObject == nullptr || pObject->GetObjectType() != GameData::EObjectType::Monster)
		{
			return nullptr;
		}

		// 보이지 않는 객체는 때릴 수 없다. 시전자에게는 맵에 없는 대상과 같다.
		Object::Monster::CMonster *const pMonster = static_cast<Object::Monster::CMonster *>(pObject);
		if (pMonster->IsDead() || !map.IsInView(m_owner.GetPosition(), pMonster->GetPosition()))
		{
			return nullptr;
		}

		return pMonster;
	}

	std::vector<Object::Monster::CMonster *> CSkillManager::findAutoTargets(const GameData::Server::Skill::SSkillRow &skill,
		const Game::SReqSkill &request, GameCoreLib::Math::SCoord2D origin) const
	{
		using GameData::Server::GameCheck::CGameCheckKeyTable;

		// 검사(checkSkill)가 승인할 때의 시전자 좌표(= origin)와 조준점으로 범위가 만들어지는 것을 확인했다.
		const GameCoreLib::Math::SCoord2D aim{static_cast<double>(request.m_aimXCm), static_cast<double>(request.m_aimYCm)};
		const GameCoreLib::Combat::SHitArea area = *GameData::MakeSkillHitArea(skill, origin, aim);
		const double reachToleranceCm = static_cast<double>(CGameCheckKeyTable::GetSkillRangeToleranceCm());

		std::vector<Object::Monster::CMonster *> targets;
		targets.reserve(request.m_targetIds.size());
		for (const uint64 targetId : request.m_targetIds)
		{
			// 보이지 않거나 죽었거나 범위 밖인 대상은 그 대상만 뺀다. 몸이 범위에 걸치면 맞는다.
			Object::Monster::CMonster *const pTarget = findTarget(static_cast<NetEntityId>(targetId));
			if (pTarget != nullptr && GameCoreLib::Combat::IsInHitArea(area, pTarget->GetPosition(),
				static_cast<double>(pTarget->GetHitRadiusCm()) + reachToleranceCm))
			{
				targets.push_back(pTarget);
			}
		}
		return targets;
	}

	std::vector<Object::Monster::CMonster *> CSkillManager::findAreaTargets(const GameData::Server::Skill::SSkillRow &skill,
		const Game::SReqSkill &request, GameCoreLib::Math::SCoord2D origin) const
	{
		const auto &map = *m_owner.GetMap();

		// 검사(checkSkill)가 승인할 때의 시전자 좌표(= origin)와 조준점으로 범위가 만들어지는 것을 확인했다.
		const GameCoreLib::Math::SCoord2D aim{static_cast<double>(request.m_aimXCm), static_cast<double>(request.m_aimYCm)};
		const GameCoreLib::Combat::SHitArea area = *GameData::MakeSkillHitArea(skill, origin, aim);

		// 1. 후보를 찾을 사각형을 정한다. 모양을 감싸는 사각형을 가장 큰 몸 반지름만큼 넓힌다(이유는 CTriggerComponent::Update).
		GameCoreLib::Math::SCoord2D min;
		GameCoreLib::Math::SCoord2D max;
		GameCoreLib::Combat::GetHitAreaBounds(area, min, max);
		const double marginCm = static_cast<double>(GameData::Server::Monster::CMonsterTable::GetMaxHitRadiusCm());
		min = {min.m_xCm - marginCm, min.m_yCm - marginCm};
		max = {max.m_xCm + marginCm, max.m_yCm + marginCm};

		// 2. 사각형이 닿는 섹터를 돌며, 살아 있고 몸이 범위에 걸치는 몬스터를 순회 순서대로 MaxTargetCount까지 모으고 멈춘다.
		//    트리거와 같이 시전자의 시야와 상관없이 범위로만 판정한다. 시야 밖에서 맞은 몬스터의 피해 통지는 그 자리를 보는 플레이어만 받는다.
		//    서버 좌표만으로 판정하므로 허용 오차는 더하지 않는다. 도는 동안에는 객체를 바꾸지 않고 ID만 모은다.
		const size_t maxCount = skill.GetMaxTargetCount();
		std::vector<NetEntityId> targetIds;
		targetIds.reserve(maxCount);
		map.ForEachObjectInBounds(min, max, [&area, maxCount, &targetIds](const Object::CObject &object)
		{
			if (object.GetObjectType() != GameData::EObjectType::Monster)
			{
				return true;
			}

			const auto &monster = static_cast<const Object::Monster::CMonster &>(object);
			if (monster.IsDead() || !GameCoreLib::Combat::IsInHitArea(area, monster.GetPosition(), static_cast<double>(monster.GetHitRadiusCm())))
			{
				return true;
			}
			targetIds.push_back(monster.GetNetEntityId());
			return targetIds.size() < maxCount;
		});

		// 3. 모은 ID를 대상으로 바꾼다. 같은 상태에서 고른 살아 있는 몬스터이므로 모두 찾는다.
		//    시야 밖 대상도 있으므로 시야를 보는 findTarget이 아니라 맵에서 바로 찾는다.
		std::vector<Object::Monster::CMonster *> targets;
		targets.reserve(targetIds.size());
		for (const NetEntityId targetId : targetIds)
		{
			targets.push_back(static_cast<Object::Monster::CMonster *>(map.FindObject(targetId)));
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

	void CSkillManager::applyHits(const GameData::Server::Skill::SSkillRow &skill, uint32 requestId, const std::vector<Object::Monster::CMonster *> &targets)
	{
		auto &map = *m_owner.GetMap();
		const uint32 attack = static_cast<uint32>(m_owner.GetRecord().m_attack);
		const uint64 casterId = static_cast<uint64>(m_owner.GetNetEntityId());

		// 1. 모든 대상에게 피해를 준다. 대상마다 타수(AttackCount)만큼 피해를 따로 계산해 타마다 통지 항목 하나를 둔다.
		//    체력이 0이 된 뒤의 타도 담는다(남은 체력 0). 항목은 대상 순서, 한 대상 안에서는 타 순서이고 대상마다 자기 항목의 구간을 기억한다.
		std::vector<Game::SSkillHit> hits;
		hits.reserve(targets.size() * skill.GetAttackCount());
		std::vector<std::pair<size_t, size_t>> hitRanges(targets.size());
		for (size_t index = 0; index < targets.size(); ++index)
		{
			Object::Monster::CMonster *const pTarget = targets[index];
			hitRanges[index].first = hits.size();
			for (uint32 attackIndex = 0; attackIndex < skill.GetAttackCount(); ++attackIndex)
			{
				Game::SSkillHit &hit = hits.emplace_back();
				hit.m_targetId = static_cast<uint64>(pTarget->GetNetEntityId());
				hit.m_damage = GameCoreLib::Combat::CalculateDamage(attack, skill.GetDamagePercent(), pTarget->GetDefense());
				hit.m_hp = pTarget->ApplyDamage(hit.m_damage);
			}
			hitRanges[index].second = hits.size();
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
					sectorHits.insert(sectorHits.end(), hits.begin() + hitRanges[index].first, hits.begin() + hitRanges[index].second);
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
			if (hits[hitRanges[index].second - 1].m_hp == 0)
			{
				targets[index]->OnDeath();
				map.LeaveObject(targets[index]->GetNetEntityId());
			}
		}
	}
}
