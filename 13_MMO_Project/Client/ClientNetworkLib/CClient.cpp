#include "ClientNetworkLibPch.h"

namespace ClientNetworkLib
{
	using namespace NetworkCommonLib;

	CClient::CClient(CClientManager &network) noexcept
		: m_network(network)
	{
	}

	bool CClient::Connect(const char *pIp, USHORT port, BYTE packetCode, DWORD timeoutMilliseconds) noexcept
	{
		if (IsActive())
			return false;

		m_sessionId = m_network.Connect(pIp, port, packetCode, timeoutMilliseconds);
		return IsActive();
	}

	void CClient::Disconnect() noexcept
	{
		m_isConnected = false;
		if (IsActive())
			m_network.Disconnect(m_sessionId);
	}

	// 클라이언트는 Tick을 가지고 매 프레임마다 이 함수를 호출한다.
	size_t CClient::Tick() noexcept
	{
		if (!IsActive())
			return 0;

		// 시작할 때 쌓여 있던 수만큼만 꺼낸다. 처리 중에 들어온 이벤트로 Tick이 끝나지 않는 일을 막는다.
		const size_t eventCount = m_network.GetQueuedEventCount(m_sessionId);
		SClientEvent event;
		size_t count = 0;
		for (; count < eventCount && m_network.TryPopEvent(m_sessionId, event); ++count)
		{
			switch (event.m_kind)
			{
			case EClientEvent::Connected:
			{
				m_isConnected = true;
				if (!onConnect())
					Disconnect();

				break;
			}
			case EClientEvent::Packet:
			{
				if (m_isConnected && !onRecv(*event.m_spPacket))
				{
					onRecvRejected();
					Disconnect();
				}

				break;
			}
			case EClientEvent::ConnectFailed:
			case EClientEvent::Disconnected:
			{
				m_sessionId = 0;
				m_isConnected = false;
				onDisconnect(event.m_kind == EClientEvent::Disconnected, event.m_error);

				break;
			}
			}
		}
		return count;
	}

	bool CClient::IsActive() const noexcept
	{
		return m_sessionId != 0;
	}

	bool CClient::IsConnected() const noexcept
	{
		return m_isConnected;
	}

	bool CClient::sendPacket(std::shared_ptr<CSerializableBuffer> spPacket) noexcept
	{
		return m_network.SendPacket(m_sessionId, std::move(spPacket));
	}
}