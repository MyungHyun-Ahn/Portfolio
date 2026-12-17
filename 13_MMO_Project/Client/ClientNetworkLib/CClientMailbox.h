#pragma once

namespace ClientNetworkLib
{
	class CSession;

	class CClientMailbox
	{
	public:
		explicit CClientMailbox(size_t maxQueuedPackets) noexcept
			: m_maxQueuedPackets(maxQueuedPackets)
		{
		}

	private:
		friend class CClientManager;
		friend class CSession;

		[[nodiscard]]
		bool tryPop(SClientEvent &outEvent) noexcept;
		[[nodiscard]]
		size_t getQueuedEventCount() noexcept;

		[[nodiscard]]
		bool pushPacket(std::shared_ptr<NetworkCommonLib::CSerializableBuffer> spPacket) noexcept;
		void publishConnected() noexcept;
		void publishTerminalEvent(EClientEvent kind, DWORD error) noexcept;

	private:
		const size_t m_maxQueuedPackets;
		std::mutex m_mailboxLock;
		// 수명 이벤트는 큐 할당 실패나 패킷 적체와 관계없이 전달한다.
		bool m_hasConnected = false;
		std::optional<SClientEvent> m_terminal;
		std::deque<std::shared_ptr<NetworkCommonLib::CSerializableBuffer>> m_packets;
	};
}
