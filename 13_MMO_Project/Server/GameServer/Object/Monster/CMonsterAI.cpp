#include "pch.h"
#include "Object/CObject.h"
#include "Skill/CSkillManager.h"
#include "Object/CUnit.h"
#include "Object/Monster/CMonsterAI.h"
#include "Object/Monster/CMonster.h"
#include "Map/CListPacketManager.h"
#include "Map/Sector/CSector.h"
#include "Map/Sector/CSectorGrid.h"
#include "Contents/CPlayerContents.h"
#include "Map/CMap.h"

namespace GameServer::Object::Monster
{
	namespace
	{
		// 걷는 동안 대상이 이 거리(cm)보다 많이 움직이면 길을 다시 찾는다.
		constexpr double kRepathDistanceCm = 50.0;
		// 대상에서 몬스터를 향한 방향에서 좌우로 이만큼(라디안, 90도)까지 벌려 선다.
		// 더 벌려도 넓게 서지 않는다. 대상의 뒤쪽으로 가려면 앞쪽을 먼저 지나므로 거기서 멈출 거리에 들어 선다.
		constexpr double kMaxApproachOffset = std::numbers::pi / 2.0;
	}

	CMonsterAI::CMonsterAI(CMonster &owner, const GameData::Server::Monster::SMonsterRow &data)
		: m_owner(owner)
		, m_data(data)
	{
		// 첫 행동 시각을 행동 간격 안에서 무작위로 정한다. 함께 나온 무리가 계속 같은 프레임에 행동하지 않게 한다.
		const auto intervalMs = static_cast<int32>(GameData::Server::Global::CGlobalKeyTable::GetMonsterActionIntervalMs());
		m_nextActionAt = std::chrono::steady_clock::now() + std::chrono::milliseconds(GameCoreLib::Math::RandomInt(0, intervalMs));
	}

	TimePoint CMonsterAI::GetNextActionAt() const noexcept
	{
		return m_nextActionAt;
	}

	void CMonsterAI::UpdateState(double tickSeconds, uint32 &remainingActionCount)
	{
		switch (m_state)
		{
		case EMonsterState::Idle:
			updateIdle(remainingActionCount);
			break;
		case EMonsterState::Chase:
			updateChase(tickSeconds, remainingActionCount);
			break;
		}

		// 길을 새로 찾을지 정한 뒤에 잇는다. 먼저 이으면 새 길이 옛 길의 모서리를 들렀다가 간다.
		m_owner.ContinueWalk(tickSeconds);
	}

	void CMonsterAI::OnDamaged(const CUnit &attacker)
	{
		// 여기서는 대상과 스킬만 정하므로 한 프레임의 행동 수에 세지 않는다. 길은 UpdateState()의 차례에 찾는다.
		if (m_state == EMonsterState::Idle)
		{
			startChase(attacker.GetNetEntityId());
		}
	}

	void CMonsterAI::updateIdle(uint32 &remainingActionCount)
	{
		if (!tryStartAction(remainingActionCount))
		{
			return;
		}

		const auto playerId = findNearestPlayer();
		if (playerId)
		{
			startChase(*playerId);
		}
	}

	void CMonsterAI::updateChase(double tickSeconds, uint32 &remainingActionCount)
	{
		// 1. 대상을 잃었으면 인식 범위에서 다시 찾고, 없으면 그 자리에서 대기로 돌아간다.
		const auto *const pTarget = findTarget();
		if (pTarget == nullptr)
		{
			if (!tryStartAction(remainingActionCount))
			{
				return;
			}

			const auto playerId = findNearestPlayer();
			if (playerId)
			{
				startChase(*playerId);
			}
			else
			{
				startIdle();
			}
			return;
		}

		// 2. 스킬이 닿는 거리보다 조금 더 다가가서 선다(GlobalKey 5). 한 번 서면 닿는 거리를 벗어날 때까지 서 있는다.
		//    두 거리가 같으면 대상이 조금만 움직여도 따라 걷게 된다.
		const auto targetPosition = pTarget->GetPosition();
		const double distanceCm = GameCoreLib::Geometry::GetDistance(m_owner.GetPosition(), targetPosition);
		const double reachCm = static_cast<double>(GameData::GetSkillReachCm(*m_pSkill));
		const double approachCm = reachCm * GameData::Server::Global::CGlobalKeyTable::GetMonsterApproachPercent() / 100.0;
		const bool isWalking = m_owner.GetDestination().has_value();
		if (isWalking && distanceCm <= approachCm)
		{
			// 대상이 다가왔거나 대상의 옆자리로 가던 중이라, 길 끝에 닿기 전에 충분히 가까워졌다.
			m_owner.StopWalk();
			return;
		}

		if (!isWalking || m_owner.IsArriving(tickSeconds))
		{
			// 서 있거나 이번 스텝에 길 끝에 선다. 서는 자리에서 스킬이 닿으면 거기 서 있는다.
			const auto standPosition = m_owner.GetDestination().value_or(m_owner.GetPosition());
			if (GameCoreLib::Geometry::GetDistance(standPosition, targetPosition) <= reachCm)
			{
				return;
			}

			// 길을 걷는 사이에 대상이 멀어졌으면 행동 간격을 기다리지 않고 다음 길로 잇는다. 기다리면 달아나기 시작한 대상을 쫓다가 멈칫한다.
			if (m_pathTargetPosition)
			{
				m_pathTargetPosition.reset();
				m_nextActionAt = std::chrono::steady_clock::now();
			}
		}
		else if (m_pathTargetPosition && GameCoreLib::Geometry::GetDistance(targetPosition, *m_pathTargetPosition) <= kRepathDistanceCm)
		{
			// 걷는 동안 대상이 거의 움직이지 않았으면 가던 길을 그대로 간다.
			return;
		}

		// 3. 길을 새로 찾는다. 차례가 오지 않았으면 걷던 몬스터는 가던 길을 계속 간다.
		if (tryStartAction(remainingActionCount))
		{
			walkToTarget(targetPosition, reachCm, approachCm);
		}
	}

	void CMonsterAI::startIdle()
	{
		m_state = EMonsterState::Idle;
		m_owner.StopWalk();
		MHLib::utils::g_pLogger->WriteLog(MHLib::utils::ELogLevel::Debug, L"GameServer", 0, std::source_location::current(),
			L"event=monster_idle monster_id=%u net_entity_id=%llu | 몬스터가 대상을 잃고 대기합니다.",
			m_data.GetMonsterId(), static_cast<uint64>(m_owner.GetNetEntityId()));
	}

	void CMonsterAI::startChase(NetEntityId targetId)
	{
		m_state = EMonsterState::Chase;
		m_targetId = targetId;
		m_pSkill = pickSkill();
		// 이전 대상에게 가던 길은 쓰지 않는다. 새 길을 찾을 때까지는 걷던 대로 걷는다.
		m_pathTargetPosition.reset();
		m_approachAngle.reset();
		m_nextActionAt = std::chrono::steady_clock::now();
		MHLib::utils::g_pLogger->WriteLog(MHLib::utils::ELogLevel::Debug, L"GameServer", 0, std::source_location::current(),
			L"event=monster_chase monster_id=%u net_entity_id=%llu target_id=%llu skill_id=%u | 몬스터가 추적을 시작합니다.",
			m_data.GetMonsterId(), static_cast<uint64>(m_owner.GetNetEntityId()), static_cast<uint64>(targetId), m_pSkill->GetSkillId());
	}

	bool CMonsterAI::tryStartAction(uint32 &remainingActionCount)
	{
		const auto now = std::chrono::steady_clock::now();
		if (remainingActionCount == 0 || now < m_nextActionAt)
		{
			return false;
		}

		--remainingActionCount;
		m_nextActionAt = now + std::chrono::milliseconds(GameData::Server::Global::CGlobalKeyTable::GetMonsterActionIntervalMs());
		return true;
	}

	void CMonsterAI::walkToTarget(GameCoreLib::Geometry::SCoord2D targetPosition, double reachCm, double approachCm)
	{
		// 1. 대상 둘레의 어느 쪽에 설지 정한다. 몬스터마다 다르게 뽑아 한 점에 모이지 않게 한다.
		//    멈출 거리보다 멀 때만 부르므로 대상과 좌표가 같아 방향이 없는 경우는 없다.
		if (!m_approachAngle)
		{
			const auto position = m_owner.GetPosition();
			const double monsterAngle = std::atan2(position.m_yCm - targetPosition.m_yCm, position.m_xCm - targetPosition.m_xCm);
			m_approachAngle = monsterAngle + GameCoreLib::Math::RandomDouble(-kMaxApproachOffset, kMaxApproachOffset);
		}

		// 2. 그쪽으로 approachCm만큼 떨어진 곳까지 걷는다.
		const auto &navMesh = m_owner.GetMap()->GetNavMesh();
		const GameCoreLib::Geometry::SCoord2D approachPosition{
			targetPosition.m_xCm + std::cos(*m_approachAngle) * approachCm,
			targetPosition.m_yCm + std::sin(*m_approachAngle) * approachCm};
		auto destination = navMesh.ProjectPoint(approachPosition);
		if (GameCoreLib::Geometry::GetDistance(destination, targetPosition) > reachCm)
		{
			destination = navMesh.ProjectPoint(targetPosition);
		}
		if (m_owner.WalkTo(destination))
		{
			m_pathTargetPosition = targetPosition;
		}
	}

	const CUnit *CMonsterAI::findTarget() const
	{
		// 대상은 언제나 플레이어의 캐릭터이므로 CUnit이다. 인식은 캐릭터만 찾고, 몬스터를 때릴 수 있는 것도 캐릭터뿐이다.
		const auto *const pTarget = static_cast<const CUnit *>(m_owner.GetMap()->FindObject(m_targetId));
		if (pTarget == nullptr || pTarget->IsDead())
		{
			return nullptr;
		}
		return pTarget;
	}

	std::optional<NetEntityId> CMonsterAI::findNearestPlayer() const
	{
		const auto position = m_owner.GetPosition();
		const auto detectArea = GameCoreLib::Geometry::MakeCircle(position, static_cast<double>(m_data.GetDetectRangeCm()));

		std::optional<NetEntityId> nearestId;
		double nearestCm = 0.0;
		m_owner.GetMap()->ForEachObjectInArea(detectArea, GameData::EObjectType::Character,
			[position, &nearestId, &nearestCm](const CObject &player)
			{
				const double distanceCm = GameCoreLib::Geometry::GetDistance(position, player.GetPosition());
				if (!nearestId || distanceCm < nearestCm)
				{
					nearestId = player.GetNetEntityId();
					nearestCm = distanceCm;
				}
				return true;
			});
		return nearestId;
	}

	const GameData::Server::Skill::SSkillRow *CMonsterAI::pickSkill() const
	{
		// 모든 몬스터에 비중이 1 이상인 스킬이 하나 이상 있는 것은 테이블 검증이 확인했다.
		const auto &skillSelector = *GameData::Server::Monster::CMonsterSkillTable::FindSkillSelector(m_data.GetMonsterId());
		return GameData::Server::Skill::CSkillTable::Find(skillSelector.SelectKey());
	}
}
