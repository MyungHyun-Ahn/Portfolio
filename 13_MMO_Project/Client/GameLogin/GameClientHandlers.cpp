#include "pch.h"
#include "MHLib/serialization/ISerializable.h"
#include "IncludePacketAll.g.h"
#include "CClientManager.h"
#include "CClient.h"
#include "GameClient.g.h"
#include "GameLoginId.h"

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
		return m_worldMove.Apply(packet);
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
		if (m_observedObjects.ClearIfRejected(m_worldMove)) onObservedClear();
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

	// 이동 처리는 클라이언트 작업에서 채운다(016 4절). 지금은 받기만 한다.
	bool GameClient::HandleResMoveStart(const SResMoveStart&) noexcept
	{
		return true;
	}

	bool GameClient::HandleNotiMoveStart(const SNotiMoveStart&) noexcept
	{
		return true;
	}

	bool GameClient::HandleResMoveStop(const SResMoveStop&) noexcept
	{
		return true;
	}

	bool GameClient::HandleNotiMoveStop(const SNotiMoveStop&) noexcept
	{
		return true;
	}

	bool GameClient::HandleNotiMoveSync(const SNotiMoveSync&) noexcept
	{
		return true;
	}

	void GameClient::onDisconnect(bool wasConnected, DWORD error) noexcept
	{
		m_login = {};
		m_worldMove = {};
		m_observedObjects.Clear();
		onObservedClear();
		onGameDisconnected(wasConnected, error);
	}
}
