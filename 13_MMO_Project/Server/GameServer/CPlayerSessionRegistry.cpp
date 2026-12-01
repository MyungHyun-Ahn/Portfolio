#include "pch.h"
#include <limits>
#include "IContents.h"
#include "PlayerId.h"
#include "CPlayerSessionRegistry.h"

namespace GameServer
{
	PlayerId CSequentialPlayerIdGenerator::operator()() noexcept
	{
		if (m_lastPlayerId == (std::numeric_limits<std::uint64_t>::max)())
		{
			return PlayerId::Invalid;
		}
		return static_cast<PlayerId>(++m_lastPlayerId);
	}

	std::optional<PlayerId> CPlayerSessionRegistry::GetPlayerId(std::uint64_t sessionId) const noexcept
	{
		std::shared_lock playerSessionsLock(m_playerSessionsRWLock);
		const auto connection = m_playerBySession.find(sessionId);
		if (connection == m_playerBySession.end())
		{
			return std::nullopt;
		}
		return connection->second;
	}
	std::optional<std::uint64_t> CPlayerSessionRegistry::GetSessionId(PlayerId playerId) const noexcept
	{
		std::shared_lock playerSessionsLock(m_playerSessionsRWLock);
		const auto connection = m_sessionByPlayer.find(playerId);
		if (connection == m_sessionByPlayer.end())
		{
			return std::nullopt;
		}
		return connection->second;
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

	PlayerId CPlayerSessionRegistry::RegisterSession(std::uint64_t sessionId,
		ContentsRuntimeLib::ContentsInstanceId ownerInstanceId) noexcept
	{
		std::unique_lock playerSessionsLock(m_playerSessionsRWLock);
		const auto connection = m_playerBySession.find(sessionId);
		if (connection != m_playerBySession.end())
		{
			return connection->second;
		}

		const auto playerId = m_playerIdGenerator();
		if (playerId == PlayerId::Invalid)
		{
			return PlayerId::Invalid;
		}

		m_playerBySession.emplace(sessionId, playerId);
		m_sessionByPlayer.emplace(playerId, sessionId);
		m_ownerByPlayer.emplace(playerId, ownerInstanceId);
		return playerId;
	}

	bool CPlayerSessionRegistry::RemoveSession(std::uint64_t sessionId, PlayerId &outPlayerId,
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

	bool CPlayerSessionRegistry::ChangeOwner(PlayerId playerId, ContentsRuntimeLib::ContentsInstanceId expectedOwnerInstanceId,
		ContentsRuntimeLib::ContentsInstanceId nextOwnerInstanceId) noexcept
	{
		std::unique_lock playerSessionsLock(m_playerSessionsRWLock);
		const auto owner = m_ownerByPlayer.find(playerId);
		if (owner == m_ownerByPlayer.end() || owner->second != expectedOwnerInstanceId)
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
