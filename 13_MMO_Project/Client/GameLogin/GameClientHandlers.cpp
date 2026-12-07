#include "pch.h"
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
		{
			return false;
		}
		m_login.OnSubmitted();
		return true;
	}

	bool GameClient::HandleResLogin(const SResLogin& packet) noexcept
	{
		if (!m_login.Apply(packet))
		{
			return false;
		}
		if (m_login.GetState() != ELoginState::Accepted)
		{
			return true;
		}
		const auto mapId = m_login.GetData().m_lastLogoutMap;
		if (!SendReqWorldMove(mapId, 0))
		{
			return false;
		}
		m_worldMove.OnSubmitted(mapId);
		return true;
	}

	bool GameClient::RequestWorldMove(std::uint32_t mapId) noexcept
	{
		if (!IsConnected() || mapId == 0 || !m_worldMove.CanRequestMove() || !SendReqWorldMove(mapId, 0))
		{
			return false;
		}
		m_worldMove.OnMoveSubmitted(mapId);
		return true;
	}

	bool GameClient::HandleResWorldMove(const SResWorldMove& packet) noexcept
	{
		if (!m_worldMove.Apply(packet))
		{
			return false;
		}
		if (m_worldMove.GetState() == CWorldMoveResponse::EState::Loading)
		{
			resetWorldMovement();
			m_observedObjects.Clear();
			onObservedClear();
		}
		return true;
	}

	bool GameClient::ReqWorldMoveCompletion() noexcept
	{
		if (!IsConnected() || m_worldMove.GetState() != CWorldMoveResponse::EState::Loading || !SendReqWorldMoveCompletion())
		{
			return false;
		}
		m_worldMove.OnCompletionSubmitted();
		return true;
	}

	bool GameClient::HandleResWorldMoveCompletion(const SResWorldMoveCompletion& packet) noexcept
	{
		if (!m_worldMove.ApplyCompletion(packet))
		{
			return false;
		}
		if (!m_selfMovement && m_moveSpeedCmPerSecond > 0 && m_worldMove.GetState() == CWorldMoveResponse::EState::Completed)
		{
			m_selfMovement.emplace(GameCoreLib::SCoord2D{static_cast<double>(packet.m_spawnXCm), static_cast<double>(packet.m_spawnYCm)},
				m_moveSpeedCmPerSecond);
		}
		if (m_observedObjects.ClearIfRejected(m_worldMove))
		{
			resetWorldMovement();
			onObservedClear();
		}
		return true;
	}

	bool GameClient::HandleNotiSpawn(const SNotiSpawn& packet) noexcept
	{
		const bool isVisible = packet.m_upObject && GetObservedObjects().contains(packet.m_upObject->m_netEntityId);
		const SObservedObject* pApplied = nullptr;
		if (!m_observedObjects.Apply(packet, m_worldMove, pApplied))
		{
			return false;
		}
		if (pApplied)
		{
			onObservedSpawn(packet.m_upObject->m_netEntityId, *pApplied);
			if (isVisible)
			{
				onObservedInconsistency(EObservedInconsistency::DuplicateSpawn, packet.m_upObject->m_netEntityId);
			}
		}
		return true;
	}

	bool GameClient::HandleNotiDespawn(const SNotiDespawn& packet) noexcept
	{
		const bool isVisible = GetObservedObjects().contains(packet.m_netEntityId);
		if (m_observedObjects.Remove(packet.m_netEntityId, m_worldMove))
		{
			onObservedDespawn(packet.m_netEntityId);
			if (!isVisible)
			{
				onObservedInconsistency(EObservedInconsistency::UnknownDespawn, packet.m_netEntityId);
			}
		}
		return true;
	}

	bool GameClient::ConfigureSelfMovement(double speedCmPerSecond, int minXCm, int minYCm, int maxXCm, int maxYCm) noexcept
	{
		if (m_worldMove.GetState() != CWorldMoveResponse::EState::Loading || !std::isfinite(speedCmPerSecond) || speedCmPerSecond <= 0 ||
			minXCm >= maxXCm || minYCm >= maxYCm)
		{
			return false;
		}
		m_moveSpeedCmPerSecond = speedCmPerSecond;
		m_minXCm = minXCm;
		m_minYCm = minYCm;
		m_maxXCm = maxXCm;
		m_maxYCm = maxYCm;
		return true;
	}

	bool GameClient::ConfigureSelfMovement() noexcept
	{
		namespace Data = GameData::Client;
		const auto *pStats = Data::Player::CCharacterBaseStatsTable::FindDefault();
		const auto *pMap = Data::World::CMapTable::Find(m_worldMove.GetMapId());
		if (pStats == nullptr || pMap == nullptr)
		{
			return false;
		}

		return ConfigureSelfMovement(pStats->GetMoveSpeedCmPerSecond(),
			pMap->GetMinXCm(), pMap->GetMinYCm(), pMap->GetMaxXCm(), pMap->GetMaxYCm());
	}

	bool GameClient::StartSelfMove(double x, double y, bool isHeld) noexcept
	{
		if (isHeld && m_pendingMoves != 0)
		{
			return false;
		}
		if (!m_selfMovement || !IsConnected() || m_worldMove.IsMovePending() || !std::isfinite(x) || !std::isfinite(y))
		{
			return false;
		}
		const int dx = static_cast<int>(std::clamp(std::round(x), static_cast<double>(m_minXCm), static_cast<double>(m_maxXCm)));
		const int dy = static_cast<int>(std::clamp(std::round(y), static_cast<double>(m_minYCm), static_cast<double>(m_maxYCm)));
		const auto p = m_selfMovement->GetPosition();
		if (!SendReqMoveStart(dx, dy, static_cast<int>(std::round(p.m_xCm)), static_cast<int>(std::round(p.m_yCm))))
		{
			return false;
		}
		m_lastMoveDestination = GameCoreLib::SCoord2D{static_cast<double>(dx), static_cast<double>(dy)};
		m_selfMovement->SetDestination(*m_lastMoveDestination);
		++m_pendingMoves;
		return true;
	}

	bool GameClient::StopSelfMove() noexcept
	{
		if (!m_selfMovement || !IsConnected() || m_worldMove.IsMovePending())
		{
			return false;
		}
		const auto p = m_selfMovement->GetPosition();
		const int x = static_cast<int>(std::round(p.m_xCm));
		const int y = static_cast<int>(std::round(p.m_yCm));
		if (!SendReqMoveStop(x, y))
		{
			return false;
		}
		m_selfMovement->StopAt({static_cast<double>(x), static_cast<double>(y)});
		m_lastMoveDestination.reset();
		++m_pendingMoves;
		return true;
	}

	bool GameClient::HandleResMoveStart(const SResMoveStart& packet) noexcept
	{
		if (m_pendingMoves)
		{
			--m_pendingMoves;
		}
		onMoveStartResponse(packet.m_result);
		return true;
	}

	bool GameClient::HandleNotiMoveStart(const SNotiMoveStart& packet) noexcept
	{
		const auto simulated = findObservedPosition(packet.m_netEntityId);
		if (!m_observedObjects.Start(packet, m_worldMove))
		{
			return false;
		}
		if (!m_worldMove.AcceptsNearby())
		{
			return true;
		}
		if (!simulated)
		{
			onObservedInconsistency(EObservedInconsistency::UnknownMove, packet.m_netEntityId);
			return true;
		}
		onObservedPosition(packet.m_netEntityId, packet.m_startXCm, packet.m_startYCm, true);
		onObservedCorrection(packet.m_netEntityId, *simulated,
			{static_cast<double>(packet.m_startXCm), static_cast<double>(packet.m_startYCm)}, false);
		return true;
	}

	bool GameClient::HandleResMoveStop(const SResMoveStop& packet) noexcept
	{
		if (m_pendingMoves)
		{
			--m_pendingMoves;
		}
		onMoveStopResponse(packet.m_result);
		return true;
	}

	bool GameClient::HandleNotiMoveStop(const SNotiMoveStop& packet) noexcept
	{
		const auto simulated = findObservedPosition(packet.m_netEntityId);
		m_observedObjects.Stop(packet, m_worldMove);
		if (!m_worldMove.AcceptsNearby())
		{
			return true;
		}
		if (!simulated)
		{
			onObservedInconsistency(EObservedInconsistency::UnknownMove, packet.m_netEntityId);
			return true;
		}
		onObservedPosition(packet.m_netEntityId, packet.m_xCm, packet.m_yCm, true);
		onObservedCorrection(packet.m_netEntityId, *simulated,
			{static_cast<double>(packet.m_xCm), static_cast<double>(packet.m_yCm)}, true);
		return true;
	}

	bool GameClient::HandleNotiMoveSync(const SNotiMoveSync& packet) noexcept
	{
		std::uint64_t id{};
		int x{};
		int y{};
		if (!m_selfMovement || !m_worldMove.GetSelfSpawn(id, x, y) || packet.m_netEntityId != id)
		{
			return true;
		}
		const auto before = m_selfMovement->GetPosition();
		const GameCoreLib::SCoord2D synced{static_cast<double>(packet.m_xCm), static_cast<double>(packet.m_yCm)};
		const bool isApplied = m_pendingMoves == 1;
		if (isApplied)
		{
			m_selfMovement->StopAt(synced);
			if (m_lastMoveDestination)
			{
				m_selfMovement->SetDestination(*m_lastMoveDestination);
			}
		}
		onSelfMoveSync(before, synced, isApplied);
		return true;
	}

	// 스킬 응답과 통지는 아직 쓰지 않는다. (020 8단계에서 채운다.)
	bool GameClient::HandleResSkill(const SResSkill&) noexcept
	{
		return true;
	}

	bool GameClient::HandleNotiSkillCast(const SNotiSkillCast&) noexcept
	{
		return true;
	}

	bool GameClient::HandleNotiSkill(const SNotiSkill&) noexcept
	{
		return true;
	}

	bool GameClient::HandleNotiSkillHit(const SNotiSkillHit&) noexcept
	{
		return true;
	}

	// 보이는 객체의 현재(시뮬레이션) 좌표. 이동 통지를 적용하기 전에 읽어 화면 오차 측정에 쓴다.
	std::optional<GameCoreLib::SCoord2D> GameClient::findObservedPosition(std::uint64_t id) const noexcept
	{
		const auto& objects = GetObservedObjects();
		const auto it = objects.find(id);
		if (it == objects.end())
		{
			return std::nullopt;
		}
		return GameCoreLib::SCoord2D{it->second.m_xCm, it->second.m_yCm};
	}

	void GameClient::resetWorldMovement() noexcept
	{
		m_selfMovement.reset();
		m_pendingMoves = 0;
		m_lastMoveDestination.reset();
		m_moveSpeedCmPerSecond = 0;
		m_minXCm = 0;
		m_minYCm = 0;
		m_maxXCm = 0;
		m_maxYCm = 0;
	}

	void GameClient::onDisconnect(bool wasConnected, DWORD error) noexcept
	{
		resetWorldMovement();
		m_login = {};
		m_worldMove = {};
		m_observedObjects.Clear();
		onObservedClear();
		onGameDisconnected(wasConnected, error);
	}
}
