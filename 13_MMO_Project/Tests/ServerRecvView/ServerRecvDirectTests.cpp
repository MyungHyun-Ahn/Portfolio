#include "ServerNetworkLibPch.h"
#include <chrono>
#include <cstdlib>
#include <latch>
#include <mutex>

namespace
{
	using namespace NetworkCommonLib;
	using namespace ServerNetworkLib;
	using namespace std::chrono_literals;

	constexpr BYTE kPacketCode = 119;
	// 이 내용의 패킷을 받으면 OnRecv가 false를 반환해 세션을 끊는다.
	constexpr char kRejectPayload = 'x';

	void Require(bool isOk, const char *pMessage)
	{
		if (isOk)
		{
			return;
		}
		CLogger::WriteEmergencyLogToStderr("FAIL receive_direct: %s\n", pMessage);
		std::_Exit(EXIT_FAILURE);
	}

	// Direct 모드: 수신 큐를 거치지 않고 IOCP 워커가 패킷마다 OnRecv를 부른다.
	class CDirectServer final : public CServer
	{
	public:
		using CServer::AcquireRecvSession;

		std::latch m_ready{1};
		std::atomic<UINT64> m_sessionId{0};
		std::atomic<bool> m_hasLeft{false};

		std::string GetPayloads()
		{
			const std::lock_guard lock(m_lock);
			return m_payloads;
		}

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
		bool OnRecv(UINT64 sessionId, CSerializableBufferView &packet) noexcept override
		{
			Require(sessionId == m_sessionId.load(), "OnRecv got another session ID");
			char payload = 0;
			Require(packet.GetDataSize() == 1 && packet.Dequeue(&payload, 1), "OnRecv payload size mismatch");
			const std::lock_guard lock(m_lock);
			m_payloads.push_back(payload);
			return payload != kRejectPayload;
		}
		void OnError(int, WCHAR *) noexcept override
		{
			Require(false, "direct server socket error");
		}
		void OnServerReady(USHORT) noexcept override
		{
			m_ready.count_down();
		}

	private:
		std::mutex m_lock;
		std::string m_payloads;
	};

	void SendPayloads(SOCKET peer, const char *pPayloads)
	{
		const SPacketHeader header{kPacketCode, 1, 0, 0};
		std::string wire;
		for (const char *pPayload = pPayloads; *pPayload != '\0'; ++pPayload)
		{
			wire.append(reinterpret_cast<const char *>(&header), sizeof(header));
			wire.push_back(*pPayload);
		}
		for (int offset = 0; offset < static_cast<int>(wire.size());)
		{
			const int sent = send(peer, wire.data() + offset, static_cast<int>(wire.size()) - offset, 0);
			Require(sent > 0, "client send failed");
			offset += sent;
		}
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

	CDirectServer server;
	g_pServer = &server;
	g_pLogger = CLogger::GetInstance();
	g_pLogger->SetMainDirectory(L"LogFile");
	SServerNetworkSettings settings{"127.0.0.1", ntohs(address.sin_port), EPacketMode::Lan, 1, 1, 1, 1, kPacketCode};
	settings.m_recvMode = ERecvMode::Direct;
	std::thread worker([&]()
	{
		Require(server.Start(settings) != FALSE, "direct server startup failed");
	});
	server.m_ready.wait();
	Require(server.GetRecvMode() == ERecvMode::Direct, "receive mode was not taken from the settings");

	const SOCKET peer = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
	Require(peer != INVALID_SOCKET && connect(peer, reinterpret_cast<const SOCKADDR *>(&address), addressSize) == 0,
		"client connect failed");
	WaitFor([&]() { return server.m_sessionId.load() != 0; }, "missing accepted session ID");
	const UINT64 sessionId = server.m_sessionId.load();

	// 한 번에 보낸 여러 패킷이 보낸 순서대로 OnRecv에 들어오고, 수신 큐에는 남지 않는다.
	SendPayloads(peer, "abc");
	WaitFor([&]() { return server.GetPayloads().size() == 3; }, "OnRecv did not receive three packets");
	Require(server.GetPayloads() == "abc", "OnRecv order mismatch");
	Require(!server.AcquireRecvSession(sessionId).PopRecvPacket(), "direct mode left a packet in the receive queue");
	Require(server.GetSessionCount() == 1 && !server.m_hasLeft.load(), "session closed while OnRecv returned true");

	// OnRecv가 false를 반환하면 같은 수신에 뒤따른 패킷은 넘기지 않고 세션을 끊는다.
	SendPayloads(peer, "dxe");
	WaitFor([&]() { return server.m_hasLeft.load(); }, "OnRecv false did not disconnect the session");
	Require(server.GetPayloads() == "abcdx", "packets after a rejected packet reached OnRecv");
	WaitFor([&]() { return server.GetSessionCount() == 0; }, "rejected session was not released");

	closesocket(peer);
	server.Stop();
	worker.join();
	g_pServer = nullptr;
	WSACleanup();
	CLogger::GetInstance()->WriteLogConsole(ELogLevel::Info, L"PASS receive_direct");
	return EXIT_SUCCESS;
}
