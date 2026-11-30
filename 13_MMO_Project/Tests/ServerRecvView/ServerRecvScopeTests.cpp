#include "ServerNetworkLibPch.h"
#include "SNetworkCounters.h"
#include <chrono>
#include <cstdlib>
#include <latch>

namespace
{
	using namespace NetworkCommonLib;
	using namespace ServerNetworkLib;
	using namespace std::chrono_literals;

	void Require(bool isOk, const char *pMessage)
	{
		if (isOk)
			return;
		CLogger::WriteEmergencyLogToStderr("FAIL receive_scope: %s\n", pMessage);
		std::_Exit(EXIT_FAILURE);
	}

	class CRecvScopeServer final : public CServer
	{
	public:
		using CServer::AcquireRecvSession;

		std::latch m_ready{1};
		std::atomic<UINT64> m_sessionId{0};
		std::atomic<unsigned> m_connectionRequests{0};
		std::atomic<bool> m_checkedRelease{false};

	private:
		bool OnConnectionRequest(const WCHAR *, USHORT) noexcept override
		{
			return m_connectionRequests.fetch_add(1) == 0;
		}
		void OnAccept(UINT64 sessionId) noexcept override
		{
			m_sessionId.store(sessionId);
		}
		void OnClientLeave(UINT64 sessionId) noexcept override
		{
			// 해제 비트는 이미 설정됐지만 마지막 패킷은 아직 큐에 남아 있다.
			Require(!AcquireRecvSession(sessionId).PopRecvPacket(), "releasing session returned its queued packet");
			m_checkedRelease.store(true);
		}
		void OnError(int, WCHAR *) noexcept override
		{
			Require(false, "receive scope server socket error");
		}
		void OnServerReady(USHORT) noexcept override
		{
			m_ready.count_down();
		}
	};

	void CheckPayload(const RecvPacketPtr &packet, char expected)
	{
		char payload = 0;
		Require(packet && packet->GetDataSize() == 1 && packet->Dequeue(&payload, 1) && payload == expected,
			"packet payload or order mismatch");
	}

	void WaitForIocpWorker(const CRecvScopeServer &server, const SOCKADDR_IN &address)
	{
		const unsigned target = server.m_connectionRequests.load() + 1;
		const SOCKET peer = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
		Require(peer != INVALID_SOCKET && connect(peer, reinterpret_cast<const SOCKADDR *>(&address), sizeof(address)) == 0,
			"worker probe connection failed");
		const auto deadline = std::chrono::steady_clock::now() + 3s;
		while (server.m_connectionRequests.load() < target)
		{
			Require(std::chrono::steady_clock::now() < deadline, "IOCP worker did not reach the next connection request");
			Sleep(1);
		}
		closesocket(peer);
	}
}

int main(void)
{
	WSADATA winsock{};
	Require(WSAStartup(MAKEWORD(2, 2), &winsock) == 0, "WSAStartup failed");
	const SOCKET portProbe = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
	SOCKADDR_IN address{};
	address.sin_family = AF_INET;
	address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	int addressSize = sizeof(address);
	Require(portProbe != INVALID_SOCKET
		&& bind(portProbe, reinterpret_cast<const SOCKADDR *>(&address), addressSize) == 0
		&& getsockname(portProbe, reinterpret_cast<SOCKADDR *>(&address), &addressSize) == 0, "port selection failed");
	closesocket(portProbe);

	constexpr BYTE kPacketCode = 119;
	CRecvScopeServer server;
	g_pServer = &server;
	g_pLogger = CLogger::GetInstance();
	g_pLogger->SetMainDirectory(L"LogFile");
	const SServerNetworkSettings settings{"127.0.0.1", ntohs(address.sin_port), EPacketMode::Lan, 1, 1, 1, 1, kPacketCode};
	std::thread worker([&]()
	{
		Require(server.Start(settings) != FALSE, "receive scope server startup failed");
	});
	server.m_ready.wait();
	const SOCKET peer = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
	Require(peer != INVALID_SOCKET && connect(peer, reinterpret_cast<const SOCKADDR *>(&address), addressSize) == 0,
		"client connect failed");
	const auto acceptDeadline = std::chrono::steady_clock::now() + 3s;
	while (server.m_sessionId.load() == 0)
	{
		Require(std::chrono::steady_clock::now() < acceptDeadline, "missing accepted session ID");
		Sleep(1);
	}
	const UINT64 sessionId = server.m_sessionId.load();
	RecvPacketPtr upHeldPacket(nullptr, CSerializableBufferView::Free);
	{
		const auto recvSession = server.AcquireRecvSession(sessionId);
		Require(!recvSession.PopRecvPacket(), "empty queue returned packets");

		constexpr int kPacketCount = 5;
		const SPacketHeader header{kPacketCode, 1, 0, 0};
		std::array<char, kPacketCount * (sizeof(header) + 1)> wire{};
		for (int sequence = 0; sequence < kPacketCount; ++sequence)
		{
			auto *pFrame = wire.data() + sequence * (sizeof(header) + 1);
			std::memcpy(pFrame, &header, sizeof(header));
			pFrame[sizeof(header)] = static_cast<char>('a' + sequence);
		}
		for (int offset = 0; offset < static_cast<int>(wire.size());)
		{
			const int sent = send(peer, wire.data() + offset, static_cast<int>(wire.size()) - offset, 0);
			Require(sent > 0, "client send failed");
			offset += sent;
		}
		const auto deadline = std::chrono::steady_clock::now() + 3s;
		while (InterlockedCompareExchange(&g_networkCounters.m_recvTps, 0, 0) < kPacketCount)
		{
			Require(std::chrono::steady_clock::now() < deadline, "receive queue was not filled");
			Sleep(1);
		}
		// 카운트는 enqueue 직전에 올라간다. 워커가 하나여서 앞선 네 건은 이미 큐에 있고 마지막 한 건도 단절 처리 전에 등록된다.
		const UINT64 otherSessionId = sessionId ^ ((sessionId & 1ULL) != 0 ? 2ULL : 1ULL);
		Require(otherSessionId != 0 && otherSessionId != sessionId, "other session ID setup failed");
		Require(!server.AcquireRecvSession(otherSessionId).PopRecvPacket(), "different session ID popped a packet");
		CheckPayload(recvSession.PopRecvPacket(), 'a');
		CheckPayload(recvSession.PopRecvPacket(), 'b');
		RecvPacketPtr upPacket(nullptr, CSerializableBufferView::Free);
		Require(server.TryPopRecvPacket(sessionId, upPacket), "single receive did not find the next packet");
		CheckPayload(upPacket, 'c');
		upHeldPacket = recvSession.PopRecvPacket();
		Require(upHeldPacket != nullptr, "receive scope did not return the fourth packet");

		// 확인용 접속은 수락하지 않는다. 같은 워커가 마지막 패킷을 등록하고 다음 수신을 게시한 뒤에 콜백을 받는다.
		WaitForIocpWorker(server, address);
		const LONG pagesBeforeClose = CRecvBuffer::GetPoolUsage();
		Require(shutdown(peer, SD_SEND) == 0, "client half-close failed");
		const auto closeDeadline = std::chrono::steady_clock::now() + 3s;
		while (CRecvBuffer::GetPoolUsage() >= pagesBeforeClose)
		{
			Require(std::chrono::steady_clock::now() < closeDeadline, "final receive did not return its page");
			Sleep(1);
		}
		// 페이지 반환은 I/O 카운트 감소보다 앞선다. 같은 워커가 다음 콜백에 도달한 뒤에 해제 여부를 검사한다.
		WaitForIocpWorker(server, address);
		Require(server.GetSessionCount() == 1 && !server.m_checkedRelease.load(),
			"session closed before the receive scope ended");
	}

	Require(server.GetSessionCount() == 0, "session was not released when the receive scope ended");
	Require(server.m_checkedRelease.load(), "release-flag case was not exercised");
	Require(!server.AcquireRecvSession(sessionId).PopRecvPacket(), "released session returned packets");
	CheckPayload(upHeldPacket, 'd');
	closesocket(peer);
	server.Stop();
	worker.join();
	g_pServer = nullptr;
	WSACleanup();
	CLogger::GetInstance()->WriteLogConsole(ELogLevel::Info, L"PASS receive_scope");
	return EXIT_SUCCESS;
}
