#include "pch.h"
#include <tuple>
#include <unordered_set>
#include <vector>
#include "IContents.h"
#include "ContentsHandle.h"
#include "CContentsRuntime.h"
#include "PlayerId.h"
#include "IncludeDbAll.h"
#include "GameDataEnums.h"
#include "SCoord2D.h"
#include "CObject.h"
#include "CCharacter.h"
#include "CPlayerContents.h"
#include "CMap.h"
#include "CMapManager.h"

namespace GameServer
{
	CMap::CMap(ContentsRuntimeLib::ContentsInstanceId instanceId, std::uint32_t mapId, std::uint32_t maxUserCount,
		std::chrono::seconds idleTimeout, CGameServer &server, CMapManager &mapManager) noexcept
		: CPlayerContents(instanceId, server)
		, m_mapId(mapId)
		, m_maxUserCount(maxUserCount)
		, m_idleTimeout(idleTimeout)
		, m_mapManager(mapManager)
		, m_emptySince(std::chrono::steady_clock::now())
	{
	}

	CMap::~CMap() = default;

	std::uint32_t CMap::GetMapId() const noexcept
	{
		return m_mapId;
	}

	std::optional<std::uint32_t> CMap::GetOccupancyIfNotFull() const noexcept
	{
		const auto occupancy = m_occupancy.load();
		if (occupancy >= m_maxUserCount)
		{
			return std::nullopt;
		}
		return occupancy;
	}

	bool CMap::TryReserveWorldMoveLocked() noexcept
	{
		// 정원 미만일 때만 한 자리를 늘린다. 경합에서 지면 갱신된 값으로 다시 확인한다.
		auto occupancy = m_occupancy.load();
		while (occupancy < m_maxUserCount)
		{
			if (m_occupancy.compare_exchange_weak(occupancy, occupancy + 1))
			{
				return true;
			}
		}
		return false;
	}

	void CMap::CancelWorldMoveReservation() noexcept
	{
		m_occupancy.fetch_sub(1);
	}

	bool CMap::IsIdle()
	{
		if (m_occupancy.load() != 0 || std::chrono::steady_clock::now() - m_emptySince < m_idleTimeout)
		{
			return false;
		}

		std::lock_guard worldMoveQueueLock(m_worldMoveQueueLock);
		return !m_isWorldMoveQueueClosed;
	}

	bool CMap::QueueWorldMove(PlayerId playerId, std::unique_ptr<CCharacter> &&upCharacter, WorldMoveApproval &&approve)
	{
		std::lock_guard worldMoveQueueLock(m_worldMoveQueueLock);
		if (m_isWorldMoveQueueClosed || !approve)
		{
			return false;
		}
		m_worldMoveQueue.emplace_back(playerId, std::move(upCharacter), std::move(approve));
		return true;
	}

	void CMap::CloseWorldMoveQueue()
	{
		WorldMoveQueue discarded;
		{
			std::lock_guard worldMoveQueueLock(m_worldMoveQueueLock);
			m_isWorldMoveQueueClosed = true;
			discarded.swap(m_worldMoveQueue);
		}
		// 버린 인계가 차지하던 자리를 돌려준다.
		m_occupancy.fetch_sub(static_cast<std::uint32_t>(discarded.size()));
	}

	void CMap::OnUpdate()
	{
		WorldMoveQueue incoming;
		{
			std::lock_guard worldMoveQueueLock(m_worldMoveQueueLock);
			incoming.swap(m_worldMoveQueue);
		}
		for (auto &[playerId, upCharacter, approve] : incoming)
		{
			acceptWorldMove(playerId, std::move(upCharacter), approve);
		}
		CPlayerContents::OnUpdate();

		// 자리가 차 있는 동안에는 유휴 시작 시각을 미룬다.
		if (m_occupancy.load() != 0)
		{
			m_emptySince = std::chrono::steady_clock::now();
		}
		else if (IsIdle())
		{
			m_mapManager.RequestRetireMap(*this);
		}
	}

	void CMap::acceptWorldMove(PlayerId playerId, std::unique_ptr<CCharacter> upCharacter, const WorldMoveApproval &approve)
	{
		// 대기 명단 등록과 캐릭터 인수를 같은 맵 워커에서 처리한다.
		if (!m_players.try_emplace(playerId, std::move(upCharacter)).second)
		{
			m_occupancy.fetch_sub(1);
			return;
		}

		m_pendingPlayers.insert(playerId);
		if (!approve(m_mapId, GetInstanceId()))
		{
			m_pendingPlayers.erase(playerId);
			m_players.erase(playerId);
			m_occupancy.fetch_sub(1);
		}
	}

	void CMap::OnPlayerDisconnected(PlayerId playerId)
	{
		m_pendingPlayers.erase(playerId);
		if (m_players.erase(playerId) != 0)
		{
			m_occupancy.fetch_sub(1);
			MHLib::utils::g_pLogger->WriteLog(MHLib::utils::ELogLevel::Debug, L"GameServer", 0, std::source_location::current(),
				L"event=player_disconnected player_id=%llu had_character=1 owner=map | 맵 플레이어 상태를 정리했습니다.",
				static_cast<unsigned long long>(playerId));
		}
	}

	bool CMap::MovePlayerTo(PlayerId playerId, CMap &target, WorldMoveApproval &&approve)
	{
		if (!CPlayerContents::MovePlayerTo(playerId, target, std::move(approve)))
		{
			return false;
		}

		m_occupancy.fetch_sub(1);
		return true;
	}

	// 이동 중인 플레이어의 추가 이동을 막는다.
	bool CMap::IsWorldMovePending(PlayerId playerId) const noexcept
	{
		return m_pendingPlayers.contains(playerId);
	}
}
