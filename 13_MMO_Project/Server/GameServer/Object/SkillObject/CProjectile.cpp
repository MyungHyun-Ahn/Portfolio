#include "pch.h"
#include "Object/CObject.h"
#include "Skill/CSkillManager.h"
#include "Object/CUnit.h"
#include "Object/Component/CTriggerComponent.h"
#include "Object/SkillObject/CSkillObject.h"
#include "Object/SkillObject/CProjectile.h"
#include "Map/CListPacketManager.h"
#include "Map/Sector/CSector.h"
#include "Map/Sector/CSectorGrid.h"
#include "Contents/CPlayerContents.h"
#include "Map/CMap.h"

namespace GameServer::Object::SkillObject
{
	CProjectile::CProjectile(const GameData::Server::Skill::SSkillRow &skill, GameCoreLib::Geometry::SCoord2D start,
		GameData::EObjectType targetType, NetEntityId casterId, uint32 requestId)
		: CSkillObject(GameData::EObjectType::Projectile, start, skill, targetType, casterId, requestId)
		, m_remainingHitCount(skill.GetMaxTargetCount())
	{
	}

	Game::SObjectDataUPtr CProjectile::MakeSpawnData() const
	{
		auto upData = std::make_unique<Game::SProjectileObjectData>();
		fillSkillSpawnData(*upData);
		return upData;
	}

	CSkillObject::EUpdateResult CProjectile::UpdateSkill(Skill::CSkillManager &manager, Map::CMap &map, double tickSeconds)
	{
		// 1. 한 스텝 움직인다. 섹터는 맞히기 뒤에 옮긴다.
		const GameCoreLib::Geometry::SCoord2D oldPosition = GetPosition();
		OnUpdate(tickSeconds);

		// 2. 이번 스텝에 지나간 구간(캡슐)으로 겹침을 갱신하고, 들어온 대상을 맞힌다.
		//    지금 위치의 원으로 보면 한 프레임에 몸보다 멀리 나가는 빠른 투사체가 대상을 건너뛴다.
		//    트리거는 맞힐 대상이 등록된 섹터만 본다. 투사체 자신은 아직 이전 섹터에 등록돼 있어도 된다.
		const GameCoreLib::Geometry::SShape segment = GameCoreLib::Geometry::MakeCapsule(oldPosition, GetPosition(),
			static_cast<double>(m_pSkill->GetProjectileRadiusCm()));
		m_trigger.SetArea(segment);
		m_trigger.Update(map);
		hitEnteredTargets(manager, map, segment);

		// 3. 관통 수를 다 썼으면 섹터를 옮기지 않고 뺀다. 퇴장은 등록된 이전 섹터를 보는 플레이어가 피해 통지 뒤에 받는다.
		//    먼저 옮기면 맞은 자리를 지나친 섹터만 보는 플레이어가 스폰과 퇴장을 한꺼번에 받는다.
		//    아니면 섹터가 바뀌었을 때 옮기고, 목적지(사거리 끝, 벽 앞, 맵 경계)에 닿았으면 뺀다. 목적지가 맵 안이라 움직인 좌표도 맵 안이고,
		//    섹터를 먼저 옮겼으므로 목적지를 보는 플레이어가 퇴장을 받는다.
		const bool isExhausted = m_remainingHitCount == 0;
		if (!isExhausted)
		{
			map.UpdateObjectSector(*this, oldPosition);
		}

		if (isExhausted || !GetDestination().has_value())
		{
			return EUpdateResult::Finished;
		}
		return EUpdateResult::Continue;
	}

	void CProjectile::OnTriggerEnter(NetEntityId targetId)
	{
		m_enteredIds.push_back(targetId);
	}

	void CProjectile::OnTriggerExit(NetEntityId targetId)
	{
		std::erase(m_enteredIds, targetId);
	}

	void CProjectile::hitEnteredTargets(Skill::CSkillManager &manager, const Map::CMap &map, const GameCoreLib::Geometry::SShape &segment)
	{
		// 벽에 가린 대상은 맞히지 않고 남겨 둔다. 모서리를 지나 드러나면 그때 맞힌다.
		const NetEntityIdVec enteredIds = std::exchange(m_enteredIds, {});
		std::vector<Object::CUnit *> targets;
		for (Object::CUnit *const pTarget : collectTargets(map, enteredIds, enteredIds.size()))
		{
			if (isBehindWall(map, segment, *pTarget))
			{
				m_enteredIds.push_back(pTarget->GetNetEntityId());
				continue;
			}
			targets.push_back(pTarget);
		}

		if (targets.empty())
		{
			return;
		}

		// 트리거는 섹터 순회 순서로 알린다. 투사체는 몸에 먼저 닿는 대상부터 맞아야 하므로 구간 시작점에서 처음 닿는 지점까지의
		// 거리로 고른다. 중심 거리로 고르면 몸이 큰 옆의 대상이 경로 위에서 먼저 닿은 대상보다 앞설 수 있다.
		// 관통 수가 남은 수보다 많이 들어왔으면 먼저 닿은 쪽만 맞힌다.
		std::sort(targets.begin(), targets.end(),
			[&segment](const Object::CUnit *pLeft, const Object::CUnit *pRight)
			{
				const double leftCm = GameCoreLib::Geometry::GetCapsuleContactDistance(segment, pLeft->GetPosition(),
					static_cast<double>(pLeft->GetBodyRadiusCm()));
				const double rightCm = GameCoreLib::Geometry::GetCapsuleContactDistance(segment, pRight->GetPosition(),
					static_cast<double>(pRight->GetBodyRadiusCm()));
				return leftCm < rightCm;
			});
		if (targets.size() > m_remainingHitCount)
		{
			targets.resize(m_remainingHitCount);
		}

		m_remainingHitCount -= static_cast<uint32>(targets.size());
		manager.ApplyHits(*m_pSkill, m_requestId, targets);
	}

	bool CProjectile::isBehindWall(const Map::CMap &map, const GameCoreLib::Geometry::SShape &segment, const Object::CUnit &target) const
	{
		// 벽 뒤에 있는 대상임을 판별하는 방법
		// 1. 이번 프레임에 지나간 선분에서 대상과 가장 가까운 점을 찾는다
		// 2. 그 점과 대상의 중심을 잇는 선분이 이어지는지 본다. 이어지지 않으면 벽 뒤다.
		const auto targetPosition = target.GetPosition();
		const auto nearest = GameCoreLib::Geometry::FindNearestOnSegment(segment.m_origin, GetPosition(), targetPosition);
		const auto &navMesh = map.GetNavMesh();
		return !navMesh.CanWalkStraight(nearest, navMesh.ProjectPoint(targetPosition));
	}

	double CProjectile::getMoveSpeedCmPerSecond() const noexcept
	{
		return static_cast<double>(m_pSkill->GetProjectileSpeedCmPerSec());
	}
}
