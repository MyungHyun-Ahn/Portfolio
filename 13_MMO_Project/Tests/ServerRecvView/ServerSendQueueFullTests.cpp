#include "ServerNetworkLibPch.h"
#include <chrono>
#include <cstdlib>
#include <latch>
#include <thread>

namespace
{
	using namespace NetworkCommonLib;
	using namespace ServerNetworkLib;
	using namespace std::chrono_literals;

	constexpr INT kMaxPendingSendCount = 4;

	void Require(bool isOk, const char *pMessage)
	{
		if (isOk)
		{
			return;
		}
		CLogger::WriteEmergencyLogToStderr("FAIL send_queue_full: %s\n", pMessage);
		std::_Exit(EXIT_FAILURE);
	}

	class CSendQueueServer final : public CServer
	{
	public:
		std::latch m_ready{1};
		std::atomic<UINT64> m_sessionId{0};
		std::atomic<bool> m_hasLeft{false};

	private:
		bool OnConnectionRequest(const WCHAR *, USHORT) noexcept override
		{
			return true;
		}
		void OnAccept(UINT64 sessionId) noexcept override
		{
			m_sessionId.store(sessionId);
		}
		void OnClientLeave(UINT64) noexcept override
		{
			m_hasLeft.store(true);
		}
		void OnError(int, WCHAR *) noexcept override
		{
			Require(false, "send queue server socket error");
		}
		void OnServerReady(USHORT) noexcept override
		{
			m_ready.count_down();
		}
	};

	LONG GetRefCount(const SendPacketPtr &spPacket)
	{
		spPacket.GetRealPtr()->IncreaseRef();
		return spPacket.GetRealPtr()->DecreaseRef();
	}

	void WaitFor(const std::function<bool()> &isDone, const char *pMessage)
	{
		const auto deadline = std::chrono::steady_clock::now() + 3s;
		while (!isDone())
		{
			Require(std::chrono::steady_clock::now() < deadline, pMessage);
			Sleep(1);
		}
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

	CSendQueueServer server;
	g_pServer = &server;
	g_pLogger = CLogger::GetInstance();
	g_pLogger->SetMainDirectory(L"LogFile");
	SServerNetworkSettings settings{"127.0.0.1", ntohs(address.sin_port), EPacketMode::Lan, 1, 1, 1, 1, 119};
	settings.m_maxPendingSendCount = kMaxPendingSendCount;
	std::thread worker([&]()
		{
			Require(server.Start(settings) != FALSE, "send queue server startup failed");
		});
	server.m_ready.wait();
	Require(server.GetRecvMode() == ERecvMode::Mailbox, "default receive mode is not Mailbox");

	const SOCKET peer = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
	Require(peer != INVALID_SOCKET && connect(peer, reinterpret_cast<const SOCKADDR *>(&address), addressSize) == 0,
		"client connect failed");
	WaitFor([&]()
		{
			return server.m_sessionId.load() != 0;
		}, "missing accepted session ID");
	const UINT64 sessionId = server.m_sessionId.load();

	auto spQueued = SendPacketPtr::MakeShared();
	auto spRejected = SendPacketPtr::MakeShared();
	*spQueued << UINT32{1};
	*spRejected << UINT32{2};

	// 맵 프레임처럼 송신 시작을 미뤄 큐를 채운다. 큐에 들어간 것마다 참조를 하나씩 든다.
	server.BeginDeferredSend();
	for (INT count = 0; count < kMaxPendingSendCount; ++count)
	{
		Require(server.SendPacket(sessionId, spQueued.GetRealPtr()), "packet within the limit was rejected");
	}
	Require(GetRefCount(spQueued) == 1 + kMaxPendingSendCount, "queued packets do not hold one reference each");

	// 상한을 넘으면 넣지 않고 올린 참조를 바로 되돌린다.
	Require(!server.SendPacket(sessionId, spRejected.GetRealPtr()), "packet over the limit was accepted");
	Require(GetRefCount(spRejected) == 1, "rejected packet leaked a reference");

	// 연결을 끊고, 보내지 못한 채 큐에 남은 버퍼의 참조를 모두 내린다. 세션 수는 큐를 비운 뒤에 줄어든다.
	WaitFor([&]()
		{
			return server.GetSessionCount() == 0;
		}, "send queue overflow did not disconnect the session");
	Require(server.m_hasLeft.load(), "overflowed session did not leave");
	Require(GetRefCount(spQueued) == 1, "released session leaked references of queued packets");

	// 프레임 끝의 송신 시작은 이미 해제된 세션을 건너뛴다.
	server.FlushDeferredSend();

	closesocket(peer);
	server.Stop();
	worker.join();
	g_pServer = nullptr;
	WSACleanup();
	CLogger::GetInstance()->WriteLogConsole(ELogLevel::Info, L"PASS send_queue_full");
	return EXIT_SUCCESS;
}
