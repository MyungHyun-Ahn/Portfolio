#include "pch.h"
#include "IncludePacketAll.g.h"
#include "IServerPacketHandler.g.h"
#include "IncludeDbAll.h"
#include "GameDataEnums.h"
#include "Server/GameDataAll.g.h"
#include "CObject.h"
#include "CMonster.h"
#include "CSector.h"
#include "CSectorGrid.h"
#include "CPlayerContents.h"
#include "CSpawner.h"
#include "CMap.h"

namespace GameServer
{
	CSpawner::CSpawner(uint32 placementId, GameCoreLib::SCoord2D center, uint32 radiusCm, uint32 respawnSeconds,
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

	uint32 CSpawner::GetPlacementId() const noexcept
	{
		return m_placementId;
	}

	GameCoreLib::SCoord2D CSpawner::GetCenter() const noexcept
	{
		return m_center;
	}

	uint32 CSpawner::GetRadiusCm() const noexcept
	{
		return m_radiusCm;
	}

	GameCoreLib::SCoord2D CSpawner::pickSpawnPosition() const
	{
		const auto radius = static_cast<int32>(m_radiusCm);
		if (radius == 0)
		{
			return m_center;
		}

		// 반경을 감싸는 정사각형에서 뽑아 원 밖이면 다시 뽑는다. 원 안에서 고르고, 평균 1.3번 안에 끝난다.
		int32 offsetXCm{};
		int32 offsetYCm{};
		do
		{
			offsetXCm = GameCoreLib::RandomInt(-radius, radius);
			offsetYCm = GameCoreLib::RandomInt(-radius, radius);
		} while (static_cast<int64>(offsetXCm) * offsetXCm + static_cast<int64>(offsetYCm) * offsetYCm >
			static_cast<int64>(radius) * radius);

		return {m_center.m_xCm + offsetXCm, m_center.m_yCm + offsetYCm};
	}

	void CSpawner::Update(TimePoint now, CMap &map)
	{
		if (!map.IsSectorActive(m_center))
		{
			return;
		}

		// spawn 시간이 된 몬스터를 소환한다.
		while (!m_respawnQueue.empty() && m_respawnQueue.front().first <= now)
		{
			const auto monsterId = m_respawnQueue.front().second;
			m_respawnQueue.pop_front();

			const auto spMonster = std::make_shared<CMonster>(monsterId, pickSpawnPosition(), this);
			const auto position = spMonster->GetPosition();
			// 스폰 범위가 맵 안인 것은 테이블 검증이 확인했고 새 객체를 넣으므로 실패하지 않는다.
			const bool entered = map.EnterObject(spMonster, std::nullopt);
			MHLib::utils::g_pLogger->WriteLog(entered ? MHLib::utils::ELogLevel::Debug : MHLib::utils::ELogLevel::Error,
				L"GameServer", 0, std::source_location::current(),
				L"event=monster_spawned entered=%d instance_id=%llu placement_id=%u monster_id=%u net_entity_id=%llu x_cm=%d y_cm=%d"
				L" | 스포너가 몬스터를 소환했습니다.",
				entered ? 1 : 0, map.GetInstanceId(), m_placementId, monsterId, static_cast<uint64>(spMonster->GetNetEntityId()),
				GameCoreLib::RoundToCm(position.m_xCm), GameCoreLib::RoundToCm(position.m_yCm));
		}
	}

	void CSpawner::EnqueueRespawn(uint32 monsterId, TimePoint now)
	{
		// 몬스터가 죽으면 리스폰 큐에 넣는다.
		m_respawnQueue.emplace_back(now + m_respawnInterval, monsterId);
	}
}
