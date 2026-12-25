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
#include "Map/Spawner/CSpawner.h"
#include "Map/CMap.h"

namespace GameServer::Map::Spawner
{
	CSpawner::CSpawner(uint32 placementId, GameCoreLib::Geometry::SCoord2D center, uint32 radiusCm, uint32 respawnSeconds,
		const std::vector<uint32> &monsterIds, TimePoint now)
		: m_placementId(placementId)
		, m_center(center)
		, m_radiusCm(radiusCm)
		, m_respawnInterval(respawnSeconds)
	{
		for (const auto monsterId : monsterIds)
		{
			m_respawnQueue.emplace_back(now, monsterId);
		}
	}

	GameCoreLib::Geometry::SCoord2D CSpawner::pickSpawnPosition(const GameCoreLib::Navigation::CNavMesh &navMesh) const
	{
		const auto radius = static_cast<int32>(m_radiusCm);
		if (radius == 0)
		{
			return m_center;
		}

		// 반경을 감싸는 정사각형에서 뽑아 원 밖이거나 땅 밖이면 다시 뽑는다. 원 안이 모두 땅이면 평균 1.3번 안에 끝난다.
		GameCoreLib::Geometry::SCoord2D position{};
		bool isInRadius{};
		do
		{
			const int32 offsetXCm = GameCoreLib::Math::RandomInt(-radius, radius);
			const int32 offsetYCm = GameCoreLib::Math::RandomInt(-radius, radius);
			position = {m_center.m_xCm + offsetXCm, m_center.m_yCm + offsetYCm};
			isInRadius = static_cast<int64>(offsetXCm) * offsetXCm + static_cast<int64>(offsetYCm) * offsetYCm <=
				static_cast<int64>(radius) * radius;
		} while (!isInRadius || !navMesh.IsWalkable(GameCoreLib::Geometry::RoundToCm(position)));

		return position;
	}

	void CSpawner::Update(TimePoint now, CMap &map)
	{
		// spawn 시간이 된 몬스터를 소환한다. 보는 플레이어가 없어도 소환한다.
		while (!m_respawnQueue.empty() && m_respawnQueue.front().first <= now)
		{
			const auto monsterId = m_respawnQueue.front().second;
			m_respawnQueue.pop_front();

			const auto spMonster = std::make_shared<Object::Monster::CMonster>(monsterId, pickSpawnPosition(map.GetNavMesh()), this);
			const auto position = spMonster->GetPosition();
			// 스폰 범위가 맵 안인 것은 테이블 검증이 확인했고 새 객체를 넣으므로 실패하지 않는다.
			const bool entered = map.EnterObject(spMonster, std::nullopt);
			MHLib::utils::g_pLogger->WriteLog(entered ? MHLib::utils::ELogLevel::Debug : MHLib::utils::ELogLevel::Error,
				L"GameServer", 0, std::source_location::current(),
				L"event=monster_spawned entered=%d instance_id=%llu placement_id=%u monster_id=%u net_entity_id=%llu x_cm=%d y_cm=%d"
				L" | 스포너가 몬스터를 소환했습니다.",
				entered ? 1 : 0, map.GetInstanceId(), m_placementId, monsterId, static_cast<uint64>(spMonster->GetNetEntityId()),
				GameCoreLib::Geometry::RoundToCm(position.m_xCm), GameCoreLib::Geometry::RoundToCm(position.m_yCm));
		}
	}

	void CSpawner::EnqueueRespawn(uint32 monsterId, TimePoint now)
	{
		// 몬스터가 죽으면 리스폰 큐에 넣는다.
		m_respawnQueue.emplace_back(now + m_respawnInterval, monsterId);
	}
}
