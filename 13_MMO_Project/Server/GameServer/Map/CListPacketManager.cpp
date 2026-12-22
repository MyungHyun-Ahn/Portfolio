#include "pch.h"
#include "Map/CListPacketManager.h"
#include "Map/Sector/CSector.h"
#include "Map/Sector/CSectorGrid.h"
#include "Contents/CPlayerContents.h"
#include "Map/CMap.h"

namespace GameServer::Map
{
	void CListPacketManager::AddDespawn(NetEntityId netEntityId, PlayerId receiverId)
	{
		m_despawnList.m_netEntityIds.push_back(static_cast<uint64>(netEntityId));
		if (m_despawnList.m_netEntityIds.size() == Game::SNotiDespawnList::kMaxNetEntityIds)
		{
			Flush(receiverId);
		}
	}

	void CListPacketManager::AddSpawn(Game::SObjectDataUPtr upObject, PlayerId receiverId)
	{
		m_spawnList.m_objects.push_back(std::move(upObject));
		if (m_spawnList.m_objects.size() == Game::SNotiSpawnList::kMaxObjects)
		{
			Flush(receiverId);
		}
	}

	void CListPacketManager::AddMoveStart(const Game::SMoveStartData &moveStart)
	{
		m_moveStartList.m_moves.push_back(moveStart);
		if (m_moveStartList.m_moves.size() == Game::SNotiMoveStartList::kMaxMoves)
		{
			FlushMoveStart();
		}
	}

	void CListPacketManager::Flush(PlayerId receiverId)
	{
		// MakePacket이 값을 송신 버퍼에 직렬화하므로 보낸 뒤 바로 비운다. clear()는 벡터 메모리를 남겨 다음 목록이 다시 쓴다.
		if (!m_despawnList.m_netEntityIds.empty())
		{
			(void)m_map.SendToPlayer(receiverId, Game::MakePacket(m_despawnList));
			m_despawnList.m_netEntityIds.clear();
		}
		
		if (!m_spawnList.m_objects.empty())
		{
			(void)m_map.SendToPlayer(receiverId, Game::MakePacket(m_spawnList));
			m_spawnList.m_objects.clear();
		}
	}

	void CListPacketManager::FlushMoveStart()
	{
		if (!m_moveStartList.m_moves.empty())
		{
			m_map.SendToSectorViewers(m_cell, Game::MakePacket(m_moveStartList));
			m_moveStartList.m_moves.clear();
		}
	}
}
