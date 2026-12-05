#include "pch.h"
#include "Server/GameDataAll.g.h"
#include "CSector.h"
#include "CSectorGrid.h"
#include "CPlayerContents.h"
#include "CMap.h"
#include "CMapManager.h"

namespace GameServer
{
	CMapManager::CMapManager(ContentsRuntimeLib::CContentsRuntime &runtime, CGameServer &server,
		ContentsRuntimeLib::ContentsInstanceId firstInstanceId, uint32 sectorViewRadius) noexcept
		: m_runtime(runtime)
		, m_server(server)
		, m_sectorViewRadius(sectorViewRadius)
		, m_nextInstanceId(firstInstanceId)
	{
	}

	std::optional<std::reference_wrapper<CMap>> CMapManager::FindOrCreateMap(uint32 mapId,
		ContentsRuntimeLib::ContentsInstanceId requestedInstanceId, ContentsRuntimeLib::ContentsInstanceId sourceId)
	{
		// 배정도 상태 변경이다. 조회부터 예약 또는 등록까지 한 쓰기 락에서 끝낸다.
		std::unique_lock mapsRWLock(m_mapsRWLock);
		if (m_isClosing)
		{
			return std::nullopt;
		}

		if (requestedInstanceId != 0)
		{
			const auto target = m_mapsByInstanceId.find(requestedInstanceId);
			if (requestedInstanceId == sourceId || target == m_mapsByInstanceId.end() ||
				target->second.get().GetMapId() != mapId || !target->second.get().TryReserveWorldMoveLocked())
			{
				return std::nullopt;
			}

			return target->second;
		}

		std::optional<std::reference_wrapper<CMap>> target;
		uint32 maxOccupancy = 0;
		bool isCurrentMap = false;
		const auto [first, last] = m_mapsById.equal_range(mapId);
		for (auto entry = first; entry != last; ++entry)
		{
			auto &map = entry->second.get();
			if (map.GetInstanceId() == sourceId)
			{
				isCurrentMap = true;
				continue;
			}

			const auto occupancy = map.GetOccupancyIfNotFull();
			if (occupancy && (!target || *occupancy > maxOccupancy
				|| (*occupancy == maxOccupancy && map.GetInstanceId() < target->get().GetInstanceId())))
			{
				target = map;
				maxOccupancy = *occupancy;
			}
		}

		if (target)
		{
			return target->get().TryReserveWorldMoveLocked() ? target : std::nullopt;
		}

		if (isCurrentMap || m_nextInstanceId == (std::numeric_limits<ContentsRuntimeLib::ContentsInstanceId>::max)())
		{
			return std::nullopt;
		}

		const auto *pMapData = GameData::Server::World::CMapTable::Find(mapId);
		const auto *pSectorLayout = GameData::Server::World::CMapTable::FindSectorLayout(mapId);
		if (pMapData == nullptr || pSectorLayout == nullptr)
		{
			return std::nullopt;
		}

		const auto instanceId = m_nextInstanceId++;
		auto upMap = std::make_unique<CMap>(instanceId, *pMapData, *pSectorLayout, m_sectorViewRadius, m_server, *this);

		const auto map = std::ref(*upMap);
		if (!map.get().TryReserveWorldMoveLocked() || !m_runtime.RegisterContents(std::move(upMap), true))
		{
			return std::nullopt;
		}

		m_mapsById.emplace(mapId, map);
		m_mapsByInstanceId.emplace(instanceId, map);
		return map;
	}

	std::optional<std::reference_wrapper<CMap>> CMapManager::FindMapOnOwnerWorker(ContentsRuntimeLib::ContentsInstanceId instanceId) const
	{
		std::shared_lock mapsRWLock(m_mapsRWLock);
		const auto map = m_mapsByInstanceId.find(instanceId);
		if (map == m_mapsByInstanceId.end())
		{
			return std::nullopt;
		}
		return map->second;
	}

	void CMapManager::RequestRetireMap(CMap &map)
	{
		const auto instanceId = map.GetInstanceId();
		const auto mapId = map.GetMapId();
		std::unique_lock mapsRWLock(m_mapsRWLock);
		// 빈 맵 알림 뒤 예약이 들어왔으면 폐쇄하지 않는다.
		if (m_isClosing || !m_mapsByInstanceId.contains(instanceId) || !map.IsIdle()
			|| !m_runtime.RequestUnregisterContents(instanceId))
		{
			return;
		}

		// 배정은 이 락 안에서만 가능하다. 유휴 맵에는 소비되지 않은 예약이나 인계가 없다.
		map.CloseWorldMoveQueue();
		const auto [first, last] = m_mapsById.equal_range(mapId);
		for (auto entry = first; entry != last; ++entry)
		{
			if (entry->second.get().GetInstanceId() == instanceId)
			{
				m_mapsById.erase(entry);
				break;
			}
		}
		m_mapsByInstanceId.erase(instanceId);
		m_retiringInstances.push_back(instanceId);
	}

	void CMapManager::ReapRetiredMaps()
	{
		// 허브 워커 하나만 마무리한다. 런타임이 파괴할 때 매니저 락을 잡고 있지 않는다.
		InstanceIdVec retiringInstances;
		{
			std::shared_lock mapsRWLock(m_mapsRWLock);
			retiringInstances = m_retiringInstances;
		}
		for (const auto instanceId : retiringInstances)
		{
			if (!m_runtime.TryFinishUnregister(instanceId))
			{
				continue;
			}
			{
				std::unique_lock mapsRWLock(m_mapsRWLock);
				std::erase(m_retiringInstances, instanceId);
			}
			MHLib::utils::g_pLogger->WriteLog(MHLib::utils::ELogLevel::Debug, L"GameServer", 0, std::source_location::current(),
				L"event=map_instance_retired instance_id=%llu | 빈 맵 인스턴스를 회수했습니다.", static_cast<uint64>(instanceId));
		}
	}

	void CMapManager::CloseWorldMoveQueues()
	{
		std::unique_lock mapsRWLock(m_mapsRWLock);
		m_isClosing = true;
		for (const auto &[instanceId, map] : m_mapsByInstanceId)
		{
			map.get().CloseWorldMoveQueue();
		}
	}

	void CMapManager::CollectPlayerCounts(std::map<uint32, std::pair<uint64, uint32>> &outPlayersByMapId) const
	{
		// 회수되는 맵은 쓰기 락에서 목록에서 빠진 뒤 파괴되므로, 읽기 락 동안 목록의 맵은 살아 있다.
		std::shared_lock mapsRWLock(m_mapsRWLock);
		for (const auto &[instanceId, map] : m_mapsByInstanceId)
		{
			const uint32 occupancy = map.get().GetOccupancy();
			auto &[playerCount, maxInstancePlayers] = outPlayersByMapId[map.get().GetMapId()];
			playerCount += occupancy;
			maxInstancePlayers = (std::max)(maxInstancePlayers, occupancy);
		}
	}
}
