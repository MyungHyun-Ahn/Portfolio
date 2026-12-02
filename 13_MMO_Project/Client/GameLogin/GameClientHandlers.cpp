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
		return m_worldMove.ApplyCompletion(packet);
	}

	// TODO: 주변 오브젝트 표시는 아직 없다. 서버가 보내도 연결이 끊기지 않도록 받아서 버린다.
	bool GameClient::HandleNotiSpawn(const SNotiSpawn& packet) noexcept
	{
		(void)packet;
		return true;
	}

	bool GameClient::HandleNotiDespawn(const SNotiDespawn& packet) noexcept
	{
		(void)packet;
		return true;
	}

	void GameClient::onDisconnect(bool wasConnected, DWORD error) noexcept
	{
		m_login = {};
		m_worldMove = {};
		onGameDisconnected(wasConnected, error);
	}
}
