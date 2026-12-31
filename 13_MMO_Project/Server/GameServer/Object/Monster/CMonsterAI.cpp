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
		// 추적을 이보다 오래 잇지 못했으면 보는 플레이어가 없어 멈춰 있던 것으로 본다. 활성 섹터에서는 매 프레임 잇는다.
		constexpr auto kChaseInterruptedAfter = std::chrono::seconds(1);
		// 대상과 좌표가 같아 방향이 없을 때, 바라보는 쪽으로 이만큼(cm) 떨어진 곳을 조준한다.
		constexpr double kFacingAimDistanceCm = 100.0;
	}

	CMonsterAI::CMonsterAI(CMonster &owner, const GameData::Server::Monster::SMonsterRow &data)
		: m_owner(owner)
		, m_data(data)
		, m_spawnPosition(owner.GetPosition())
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
		case EMonsterState::Attack:
			updateAttack(tickSeconds, remainingActionCount);
			break;
		case EMonsterState::Return:
			updateReturn(remainingActionCount);
			break;
		}

		// 길을 새로 찾을지 정한 뒤에 잇는다. 먼저 이으면 새 길이 옛 길의 모서리를 들렀다가 간다.
		m_owner.ContinueWalk(tickSeconds);
	}

	void CMonsterAI::OnDamaged(const CUnit &attacker)
	{
		// 쫓거나 공격하는 중에는 대상을 바꾸지 않는다.
		if (m_state == EMonsterState::Chase || m_state == EMonsterState::Attack)
		{
			return;
		}

		// 죽은 사람은 쫓지 않는다.
		// 죽기 전에 놓아 둔 지속 범위나 투사체에 맞으면 때린 사람이 이미 죽어 있다.
		if (attacker.IsDead())
		{
			return;
		}

		// 여기서는 쫓을 수 있는지 보고 대상과 스킬만 정하므로 한 프레임의 행동 수에 세지 않는다. 걸어갈 길은 UpdateState()의 차례에 찾는다.
		if (canStartChase(attacker.GetPosition()))
		{
			startChase(attacker.GetNetEntityId());
		}
	}

	void CMonsterAI::OnArrived()
	{
		// 돌아갈 때 걷는 길은 항상 스폰된 자리에서 끝난다.
		if (m_state == EMonsterState::Return)
		{
			startIdle();
		}
	}

	void CMonsterAI::OnSkillUsed()
	{
		m_state = EMonsterState::Attack;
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
		// 1. 추적이 끊겼거나 스폰된 자리에서 너무 멀어졌으면 대상이 있어도 돌아간다.
		if (isChaseInterrupted() || isBeyondChaseRange())
		{
			startReturn();
			return;
		}
		m_lastChaseAt = std::chrono::steady_clock::now();

		// 2. 대상을 잃었으면 인식 범위에서 다시 찾고, 없으면 돌아간다.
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
				startReturn();
			}
			return;
		}

		// 3. 대상에게 스킬을 쓸 자리까지 다가간다. 그 자리에 서 있으면 스킬을 쓰고, 가던 길을 그대로 가면 될 때는 그냥 둔다.
		const auto targetPosition = pTarget->GetPosition();
		const double reachCm = static_cast<double>(GameData::GetSkillReachCm(*m_pSkill));
		const double approachCm = reachCm * GameData::Server::Global::CGlobalKeyTable::GetMonsterApproachPercent() / 100.0;
		const bool needsNewPath = approachTarget(targetPosition, reachCm, approachCm, tickSeconds);
		if (!needsNewPath)
		{
			if (!m_owner.GetDestination())
			{
				tryUseSkill(targetPosition, remainingActionCount);
			}
			return;
		}

		// 4. 길을 새로 찾는다. 차례가 오지 않았으면 걷던 몬스터는 가던 길을 계속 간다.
		if (tryStartAction(remainingActionCount))
		{
			walkToTarget(targetPosition, reachCm, approachCm);
		}
	}

	bool CMonsterAI::approachTarget(GameCoreLib::Geometry::SCoord2D targetPosition, double reachCm, double approachCm, double tickSeconds)
	{
		// 스킬이 닿는 거리보다 조금 더 다가가서 선다(GlobalKey 5). 한 번 서면 닿는 거리를 벗어날 때까지 서 있는다.
		// 두 거리가 같으면 대상이 조금만 움직여도 따라 걷게 된다.
		const double distanceCm = GameCoreLib::Geometry::GetDistance(m_owner.GetPosition(), targetPosition);
		const auto destination = m_owner.GetDestination();
		if (destination && distanceCm <= approachCm)
		{
			// 대상이 다가왔거나 대상의 옆자리로 가던 중이라, 길 끝에 닿기 전에 충분히 가까워졌다.
			m_owner.StopWalk();
			return false;
		}

		if (!destination || m_owner.IsArriving(tickSeconds))
		{
			// 서 있거나 이번 스텝에 길 끝에 선다. 서는 자리에서 스킬이 닿으면 거기 서 있는다.
			const double standDistanceCm = destination ? GameCoreLib::Geometry::GetDistance(*destination, targetPosition) : distanceCm;
			if (standDistanceCm <= reachCm)
			{
				return false;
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
			return false;
		}
		return true;
	}

	void CMonsterAI::updateAttack(double tickSeconds, uint32 &remainingActionCount)
	{
		// 1. 보는 플레이어가 없어 멈춰 있었으면, 오래전에 시작한 시전이 발동하지 않게 지우고 돌아간다.
		if (isChaseInterrupted())
		{
			m_owner.GetSkillManager().CancelCast();
			startReturn();
			return;
		}
		m_lastChaseAt = std::chrono::steady_clock::now();

		// 2. 이동 잠금이 끝나고 시전도 발동할 때까지 기다린다. 끝나는 시각이 지난 시전도 이 프레임의 스킬 갱신(CMap::updateSkills)에서 발동하므로,
		//    잠금만 보고 다음 스킬을 쓰면 남아 있던 시전이 플레이어의 이동보다 먼저 발동한다.
		if (std::chrono::steady_clock::now() < m_owner.GetMoveLockedUntil() || m_owner.GetSkillManager().IsCasting())
		{
			return;
		}

		// 3. 다음 스킬을 뽑고 같은 대상을 이어서 쫓는다.
		m_state = EMonsterState::Chase;
		prepareSkill();
		updateChase(tickSeconds, remainingActionCount);
	}

	void CMonsterAI::updateReturn(uint32 &remainingActionCount)
	{
		if (m_owner.GetDestination())
		{
			// 돌아가는 중에도 대기할 때처럼 주변을 찾는다. 사냥 영역으로 돌아온 플레이어가 있으면 다시 쫓는다.
			updateIdle(remainingActionCount);
			return;
		}

		// 대상이 처음부터 스킬이 닿는 곳에 있었으면 한 발도 걷지 않고 쫓았으므로 이미 스폰된 자리다.
		if (m_owner.GetPosition() == m_spawnPosition)
		{
			startIdle();
			return;
		}

		// 스폰된 자리에서 걸어왔으므로 돌아가는 길이 항상 있다.
		if (tryStartAction(remainingActionCount))
		{
			(void)m_owner.WalkTo(m_spawnPosition);
		}
	}

	void CMonsterAI::startIdle()
	{
		m_state = EMonsterState::Idle;
		m_owner.RestoreHp(m_owner.GetMaxHp());
		MHLib::utils::g_pLogger->WriteLog(MHLib::utils::ELogLevel::Debug, L"GameServer", 0, std::source_location::current(),
			L"event=monster_idle monster_id=%u net_entity_id=%llu | 몬스터가 스폰된 자리로 돌아와 대기합니다.",
			m_data.GetMonsterId(), static_cast<uint64>(m_owner.GetNetEntityId()));
	}

	void CMonsterAI::startChase(NetEntityId targetId)
	{
		m_state = EMonsterState::Chase;
		m_targetId = targetId;
		m_lastChaseAt = std::chrono::steady_clock::now();
		prepareSkill();
		MHLib::utils::g_pLogger->WriteLog(MHLib::utils::ELogLevel::Debug, L"GameServer", 0, std::source_location::current(),
			L"event=monster_chase monster_id=%u net_entity_id=%llu target_id=%llu skill_id=%u | 몬스터가 추적을 시작합니다.",
			m_data.GetMonsterId(), static_cast<uint64>(m_owner.GetNetEntityId()), static_cast<uint64>(targetId), m_pSkill->GetSkillId());
	}

	void CMonsterAI::startReturn()
	{
		m_state = EMonsterState::Return;
		m_owner.StopWalk();
		MHLib::utils::g_pLogger->WriteLog(MHLib::utils::ELogLevel::Debug, L"GameServer", 0, std::source_location::current(),
			L"event=monster_return monster_id=%u net_entity_id=%llu | 몬스터가 추적을 그만두고 돌아갑니다.",
			m_data.GetMonsterId(), static_cast<uint64>(m_owner.GetNetEntityId()));
	}

	void CMonsterAI::prepareSkill()
	{
		m_pSkill = pickSkill();
		// 전에 가던 길은 쓰지 않는다. 새 길을 찾을 때까지는 걷던 대로 걷는다.
		m_pathTargetPosition.reset();
		m_approachAngle.reset();
		m_nextActionAt = std::chrono::steady_clock::now();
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
		const bool isOutOfReach = GameCoreLib::Geometry::GetDistance(destination, targetPosition) > reachCm;
		if (isOutOfReach || isDetour(destination, targetPosition, reachCm))
		{
			destination = navMesh.ProjectPoint(targetPosition);
		}
		if (m_owner.WalkTo(destination))
		{
			m_pathTargetPosition = targetPosition;
		}
	}

	void CMonsterAI::tryUseSkill(GameCoreLib::Geometry::SCoord2D targetPosition, uint32 &remainingActionCount)
	{
		auto &skillManager = m_owner.GetSkillManager();
		if (remainingActionCount == 0 || std::chrono::steady_clock::now() < skillManager.GetReadyAt(m_pSkill->GetSkillId()))
		{
			return;
		}
		--remainingActionCount;

		// 대상의 자리를 조준한다. 대상과 좌표가 같으면 방향이 없으므로 바라보는 쪽을 조준한다. 좌표는 클라이언트가 받는 정수로 비교한다.
		const auto position = m_owner.GetPosition();
		auto aim = GameCoreLib::Geometry::RoundToCm(targetPosition);
		if (aim == GameCoreLib::Geometry::RoundToCm(position))
		{
			const auto facing = m_owner.GetFacing();
			aim = GameCoreLib::Geometry::RoundToCm({position.m_xCm + facing.m_xCm * kFacingAimDistanceCm,
				position.m_yCm + facing.m_yCm * kFacingAimDistanceCm});
		}

		Game::SReqSkill request;
		request.m_skillId = m_pSkill->GetSkillId();
		request.m_targetId = static_cast<uint64>(m_targetId);
		request.m_aimXCm = aim.m_xCm;
		request.m_aimYCm = aim.m_yCm;
		// 반환값은 플레이어의 연결을 끊을지 정하는 값이다. 승인됐는지는 OnSkillUsed로 안다.
		(void)skillManager.UseSkill(request);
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

	bool CMonsterAI::isDetour(GameCoreLib::Geometry::SCoord2D destination, GameCoreLib::Geometry::SCoord2D targetPosition,
		double reachCm) const
	{
		// 직선거리는 걷는 거리보다 길지 않다. 직선거리로 재도 돌아가는 것이 아니면 대상까지의 길은 찾지 않아도 된다.
		const double walkCm = getWalkDistanceCm(destination);
		if (walkCm <= GameCoreLib::Geometry::GetDistance(m_owner.GetPosition(), targetPosition) + reachCm)
		{
			return false;
		}

		return walkCm > getWalkDistanceCm(m_owner.GetMap()->GetNavMesh().ProjectPoint(targetPosition)) + reachCm;
	}

	double CMonsterAI::getWalkDistanceCm(GameCoreLib::Geometry::SCoord2D destination) const
	{
		const auto &navMesh = m_owner.GetMap()->GetNavMesh();
		auto position = navMesh.ProjectPoint(m_owner.GetPosition());
		double walkCm = 0.0;
		for (const auto &point : navMesh.FindPath(position, destination))
		{
			walkCm += GameCoreLib::Geometry::GetDistance(position, point);
			position = point;
		}
		return walkCm;
	}

	bool CMonsterAI::isChaseInterrupted() const noexcept
	{
		return std::chrono::steady_clock::now() - m_lastChaseAt > kChaseInterruptedAfter;
	}

	bool CMonsterAI::isBeyondChaseRange() const noexcept
	{
		return GameCoreLib::Geometry::GetDistance(m_owner.GetPosition(), m_spawnPosition) > m_data.GetChaseRangeCm();
	}

	bool CMonsterAI::canStartChase(GameCoreLib::Geometry::SCoord2D playerPosition) const
	{
		// 추적 한계 밖에서 쫓기 시작하면 바로 다음 프레임에 다시 귀환으로 바뀐다.
		if (isBeyondChaseRange())
		{
			return false;
		}

		const double huntingRadiusCm = GameData::Server::Monster::CMonsterTable::GetHuntingRadiusCm(m_data);
		if (GameCoreLib::Geometry::GetDistance(playerPosition, m_spawnPosition) > huntingRadiusCm)
		{
			return false;
		}

		// 가는 길이 추적 한계를 벗어나면 닿기 전에 돌아서게 되고, 돌아가다가 다시 쫓기를 끝없이 반복한다.
		// 점과 점 사이는 직선이고 추적 한계는 원이므로, 꺾이는 점들이 안에 있으면 길 전체가 안에 있다.
		const auto &navMesh = m_owner.GetMap()->GetNavMesh();
		const auto start = navMesh.ProjectPoint(m_owner.GetPosition());
		for (const auto &point : navMesh.FindPath(start, navMesh.ProjectPoint(playerPosition)))
		{
			if (GameCoreLib::Geometry::GetDistance(point, m_spawnPosition) > m_data.GetChaseRangeCm())
			{
				return false;
			}
		}
		return true;
	}

	std::optional<NetEntityId> CMonsterAI::findNearestPlayer() const
	{
		const auto position = m_owner.GetPosition();
		const auto detectArea = GameCoreLib::Geometry::MakeCircle(position, static_cast<double>(m_data.GetDetectRangeCm()));

		std::optional<NetEntityId> nearestId;
		double nearestCm = 0.0;
		m_owner.GetMap()->ForEachObjectInArea(detectArea, GameData::EObjectType::Character,
			[this, position, &nearestId, &nearestCm](const CObject &player)
			{
				// 쫓을 수 있는지 볼 때 길을 찾으므로 거리를 먼저 비교한다.
				const double distanceCm = GameCoreLib::Geometry::GetDistance(position, player.GetPosition());
				const bool isNearer = !nearestId || distanceCm < nearestCm;
				if (isNearer && canStartChase(player.GetPosition()))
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
		using GameData::Server::Monster::CMonsterSkillTable;
		const auto &skillManager = m_owner.GetSkillManager();
		uint32 skillId = CMonsterSkillTable::FindSkillSelector(m_data.GetMonsterId())->SelectKey();
		if (std::chrono::steady_clock::now() < skillManager.GetReadyAt(skillId))
		{
			const auto &rows = *CMonsterSkillTable::FindByMonsterId(m_data.GetMonsterId());
			const auto earliest = std::min_element(rows.begin(), rows.end(), [&skillManager](const auto *pLeft, const auto *pRight)
				{
					return skillManager.GetReadyAt(pLeft->GetSkillId()) < skillManager.GetReadyAt(pRight->GetSkillId());
				});
			skillId = (*earliest)->GetSkillId();
		}
		return GameData::Server::Skill::CSkillTable::Find(skillId);
	}
}
