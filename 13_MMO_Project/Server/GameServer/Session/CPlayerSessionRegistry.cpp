#include "pch.h"
#include "Session/CPlayerSessionRegistry.h"

namespace GameServer::Session
{
	PlayerId CSequentialPlayerIdGenerator::operator()() noexcept
	{
		// uint64라 운영 수명 안에 고갈되지 않으므로 고갈은 고려하지 않는다.
		return static_cast<PlayerId>(++m_lastPlayerId);
	}

	std::optional<PlayerId> CPlayerSessionRegistry::GetPlayerId(uint64 sessionId) const noexcept
	{
		std::shared_lock playerSessionsLock(m_playerSessionsRWLock);
		const auto connection = m_playerBySession.find(sessionId);
		if (connection == m_playerBySession.end())
		{
			return std::nullopt;
		}
		return connection->second;
	}
	std::optional<uint64> CPlayerSessionRegistry::GetSessionId(PlayerId playerId) const noexcept
	{
		std::shared_lock playerSessionsLock(m_playerSessionsRWLock);
		const auto connection = m_sessionByPlayer.find(playerId);
		if (connection == m_sessionByPlayer.end())
		{
			return std::nullopt;
		}
		return connection->second;
	}

	void CPlayerSessionRegistry::GetSessionIds(const PlayerIdVec &playerIds, SessionIdVec &outSessionIds) const
	{
		outSessionIds.reserve(outSessionIds.size() + playerIds.size());

		std::shared_lock playerSessionsLock(m_playerSessionsRWLock);
		for (const auto playerId : playerIds)
		{
			const auto connection = m_sessionByPlayer.find(playerId);
			if (connection != m_sessionByPlayer.end())
			{
				outSessionIds.push_back(connection->second);
			}
		}
	}

	std::optional<ContentsRuntimeLib::ContentsInstanceId> CPlayerSessionRegistry::GetOwner(PlayerId playerId) const noexcept
	{
		std::shared_lock playerSessionsLock(m_playerSessionsRWLock);
		const auto owner = m_ownerByPlayer.find(playerId);
		if (owner == m_ownerByPlayer.end())
		{
			return std::nullopt;
		}
		return owner->second;
	}

	PlayerId CPlayerSessionRegistry::RegisterSession(uint64 sessionId,
		ContentsRuntimeLib::ContentsInstanceId ownerInstanceId) noexcept
	{
		std::unique_lock playerSessionsLock(m_playerSessionsRWLock);
		const auto playerId = m_playerIdGenerator();
		m_playerBySession.emplace(sessionId, playerId);
		m_sessionByPlayer.emplace(playerId, sessionId);
		m_ownerByPlayer.emplace(playerId, ownerInstanceId);
		return playerId;
	}

	bool CPlayerSessionRegistry::RemoveSession(uint64 sessionId, PlayerId &outPlayerId,
		ContentsRuntimeLib::ContentsInstanceId &outOwnerInstanceId) noexcept
	{
		std::unique_lock playerSessionsLock(m_playerSessionsRWLock);
		const auto connection = m_playerBySession.find(sessionId);
		if (connection == m_playerBySession.end())
		{
			return false;
		}

		outPlayerId = connection->second;
		outOwnerInstanceId = m_ownerByPlayer.extract(outPlayerId).mapped();
		m_sessionByPlayer.erase(outPlayerId);
		m_playerBySession.erase(connection);
		return true;
	}

	bool CPlayerSessionRegistry::ChangeOwner(PlayerId playerId, ContentsRuntimeLib::ContentsInstanceId nextOwnerInstanceId) noexcept
	{
		std::unique_lock playerSessionsLock(m_playerSessionsRWLock);
		const auto owner = m_ownerByPlayer.find(playerId);
		if (owner == m_ownerByPlayer.end())
		{
			return false;
		}
		owner->second = nextOwnerInstanceId;
		return true;
	}
	
	void CPlayerSessionRegistry::Clear() noexcept
	{
		std::unique_lock playerSessionsLock(m_playerSessionsRWLock);
		m_playerBySession.clear();
		m_sessionByPlayer.clear();
		m_ownerByPlayer.clear();
	}
}
