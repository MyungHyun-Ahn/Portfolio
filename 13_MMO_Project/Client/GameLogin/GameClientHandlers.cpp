#include "pch.h"
#include "MHLib/serialization/ISerializable.h"
#include "IncludePacketAll.g.h"
#include "CClientManager.h"
#include "CClient.h"
#include "GameClient.g.h"
#include "GameLoginId.h"
#include "Client/GameDataAll.g.h"
#include <algorithm>
#include <cmath>

namespace Game
{
	bool GameClient::ReqLogin(const std::wstring& loginId) noexcept
	{
		if (!IsConnected() || !m_login.CanRequest() ||
			!IsValidLoginId(loginId) || !SendReqLogin(loginId))
			return false;
		m_login.OnSubmitted();
		return true;
	}

	bool GameClient::HandleResLogin(const SResLogin& packet) noexcept
	{
		if (!m_login.Apply(packet)) return false;
		if (m_login.GetState() != ELoginState::Accepted) return true;
		const auto mapId = m_login.GetData().m_lastLogoutMap;
		if (!SendReqWorldMove(mapId, 0)) return false;
		m_worldMove.OnSubmitted(mapId);
		return true;
	}

	bool GameClient::HandleResWorldMove(const SResWorldMove& packet) noexcept
	{
		if (!m_worldMove.Apply(packet)) return false;
		if (m_worldMove.GetState() == CWorldMoveResponse::EState::Loading)
		{
			ResetWorldMovement();
			m_observedObjects.Clear();
			onObservedClear();
		}
		return true;
	}

	bool GameClient::ReqWorldMoveCompletion() noexcept
	{
		if (!IsConnected() || m_worldMove.GetState() != CWorldMoveResponse::EState::Loading || !SendReqWorldMoveCompletion()) return false;
		m_worldMove.OnCompletionSubmitted();
		return true;
	}

	bool GameClient::HandleResWorldMoveCompletion(const SResWorldMoveCompletion& packet) noexcept
	{
		if (!m_worldMove.ApplyCompletion(packet)) return false;
		if (!m_selfMovement && m_moveSpeed > 0 && m_worldMove.GetState() == CWorldMoveResponse::EState::Completed)
			m_selfMovement.emplace(GameCoreLib::SCoord2D{double(packet.m_spawnXCm), double(packet.m_spawnYCm)}, m_moveSpeed, m_tickSeconds);
		if (m_observedObjects.ClearIfRejected(m_worldMove))
		{
			ResetWorldMovement();
			onObservedClear();
		}
		return true;
	}

	bool GameClient::HandleNotiSpawn(const SNotiSpawn& packet) noexcept
	{
		const SObservedObject* applied = nullptr;
		if (!m_observedObjects.Apply(packet, m_worldMove, applied)) return false;
		if (applied) onObservedSpawn(packet.m_upObject->m_netEntityId, *applied);
		return true;
	}

	bool GameClient::HandleNotiDespawn(const SNotiDespawn& packet) noexcept
	{
		if (m_observedObjects.Remove(packet.m_netEntityId, m_worldMove))
			onObservedDespawn(packet.m_netEntityId);
		return true;
	}

	bool GameClient::ConfigureSelfMovement(double speed, double seconds, int minX, int minY, int maxX, int maxY) noexcept
	{
		if (m_worldMove.GetState() != CWorldMoveResponse::EState::Loading || !std::isfinite(speed) || speed <= 0 ||
			!std::isfinite(seconds) || seconds <= 0 || minX >= maxX || minY >= maxY) return false;
		m_moveSpeed = speed; m_tickSeconds = seconds;
		m_minX = minX; m_minY = minY; m_maxX = maxX; m_maxY = maxY;
		return true;
	}

	bool GameClient::ConfigureSelfMovement(double tickSeconds) noexcept
	{
		namespace Data = GameData::Client;
		const auto *pStats = Data::Player::CCharacterBaseStatsTable::FindDefault();
		const auto *pMap = Data::World::CMapTable::Find(m_worldMove.GetMapId());
		if (pStats == nullptr || pMap == nullptr)
		{
			return false;
		}

		return ConfigureSelfMovement(pStats->GetMoveSpeedCmPerSecond(), tickSeconds,
			pMap->GetMinXCm(), pMap->GetMinYCm(), pMap->GetMaxXCm(), pMap->GetMaxYCm());
	}

	bool GameClient::StartSelfMove(double x, double y, bool isHeld) noexcept
	{
		if (isHeld && m_pendingMoves != 0)
		{
			return false;
		}
		if (!m_selfMovement || !IsConnected() || !std::isfinite(x) || !std::isfinite(y)) return false;
		const int dx = static_cast<int>(std::clamp(std::round(x), double(m_minX), double(m_maxX)));
		const int dy = static_cast<int>(std::clamp(std::round(y), double(m_minY), double(m_maxY)));
		const auto p = m_selfMovement->GetPosition();
		if (!SendReqMoveStart(dx, dy, static_cast<int>(std::round(p.m_xCm)), static_cast<int>(std::round(p.m_yCm)))) return false;
		m_lastMoveDestination = GameCoreLib::SCoord2D{double(dx), double(dy)};
		m_selfMovement->SetDestination(*m_lastMoveDestination);
		++m_pendingMoves;
		return true;
	}

	bool GameClient::StopSelfMove() noexcept
	{
		if (!m_selfMovement || !IsConnected()) return false;
		const auto p = m_selfMovement->GetPosition();
		const int x = static_cast<int>(std::round(p.m_xCm)), y = static_cast<int>(std::round(p.m_yCm));
		if (!SendReqMoveStop(x, y)) return false;
		m_selfMovement->StopAt({double(x), double(y)});
		m_lastMoveDestination.reset();
		++m_pendingMoves;
		return true;
	}

	bool GameClient::HandleResMoveStart(const SResMoveStart&) noexcept
	{
		if (m_pendingMoves) --m_pendingMoves;
		return true;
	}

	bool GameClient::HandleNotiMoveStart(const SNotiMoveStart& packet) noexcept
	{
		if (!m_observedObjects.Start(packet, m_worldMove)) return false;
		if (m_worldMove.AcceptsNearby() && GetObservedObjects().contains(packet.m_netEntityId))
			onObservedPosition(packet.m_netEntityId, packet.m_startXCm, packet.m_startYCm, true);
		return true;
	}

	bool GameClient::HandleResMoveStop(const SResMoveStop&) noexcept
	{
		if (m_pendingMoves) --m_pendingMoves;
		return true;
	}

	bool GameClient::HandleNotiMoveStop(const SNotiMoveStop& packet) noexcept
	{
		m_observedObjects.Stop(packet, m_worldMove);
		if (m_worldMove.AcceptsNearby() && GetObservedObjects().contains(packet.m_netEntityId))
			onObservedPosition(packet.m_netEntityId, packet.m_xCm, packet.m_yCm, true);
		return true;
	}

	bool GameClient::HandleNotiMoveSync(const SNotiMoveSync& packet) noexcept
	{
		std::uint64_t id{};
		int x{}, y{};
		if (m_pendingMoves == 1 && m_selfMovement && m_worldMove.GetSelfSpawn(id, x, y) && packet.m_netEntityId == id)
		{
			m_selfMovement->StopAt({double(packet.m_xCm), double(packet.m_yCm)});
			if (m_lastMoveDestination) m_selfMovement->SetDestination(*m_lastMoveDestination);
		}
		return true;
	}

	void GameClient::ResetWorldMovement() noexcept
	{
		m_selfMovement.reset();
		m_pendingMoves = 0;
		m_lastMoveDestination.reset();
		m_moveSpeed = 0;
		m_tickSeconds = 0;
		m_minX = m_minY = m_maxX = m_maxY = 0;
	}

	void GameClient::onDisconnect(bool wasConnected, DWORD error) noexcept
	{
		ResetWorldMovement();
		m_login = {};
		m_worldMove = {};
		m_observedObjects.Clear();
		onObservedClear();
		onGameDisconnected(wasConnected, error);
	}
}
