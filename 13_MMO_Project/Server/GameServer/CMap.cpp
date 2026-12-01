#include "pch.h"
#include <tuple>
#include <unordered_set>
#include <vector>
#include "IContents.h"
#include "PlayerId.h"
#include "IncludeDbAll.h"
#include "GameDataEnums.h"
#include "SCoord2D.h"
#include "CObject.h"
#include "CCharacter.h"
#include "CPlayerContents.h"
#include "CMap.h"

namespace GameServer
{
	CMap::CMap(ContentsRuntimeLib::ContentsInstanceId instanceId, std::uint32_t mapId, CGameServer &server) noexcept
		: CPlayerContents(instanceId, server)
		, m_mapId(mapId)
	{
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
	}
	void CMap::acceptWorldMove(PlayerId playerId, std::unique_ptr<CCharacter> upCharacter, const WorldMoveApproval &approve)
	{
		// 대기 명단 등록과 캐릭터 인수를 같은 맵 워커에서 처리한다.
		if (!m_players.try_emplace(playerId, std::move(upCharacter)).second)
		{
			return;
		}
		m_pendingPlayers.insert(playerId);
		if (!approve(m_mapId, GetInstanceId()))
		{
			m_pendingPlayers.erase(playerId);
			m_players.erase(playerId);
		}
	}

	void CMap::OnPlayerDisconnected(PlayerId playerId)
	{
		m_pendingPlayers.erase(playerId);
		if (m_players.erase(playerId) != 0)
		{
			MHLib::utils::g_pLogger->WriteLog(MHLib::utils::ELogLevel::Debug, L"GameServer", 0, std::source_location::current(),
				L"event=player_disconnected player_id=%llu had_character=1 owner=map | 맵 플레이어 상태를 정리했습니다.",
				static_cast<unsigned long long>(playerId));
		}
	}

	// 이동 중인 플레이어의 추가 이동을 막는다.
	bool CMap::IsWorldMovePending(PlayerId playerId) const noexcept
	{
		return m_pendingPlayers.contains(playerId);
	}
}
