#include "pch.h"
#include "CClientManager.h"
#include "CClient.h"
#include "GameClient.g.h"
#include "SClientNetworkSettings.h"
#include <cstdio>
#include <charconv>
#include <cstring>
#include <cstdlib>

// 릴리스 빌드에서도 요청 실행과 실패 진단을 유지한다.
#define CHECK(expression) do { if (!(expression)) { std::fprintf(stderr, "WorldMovementLifecycleTests:%d: %s\n", __LINE__, #expression); std::exit(EXIT_FAILURE); } } while (false)

namespace
{
	class CClientFixture final : public Game::GameClient
	{
	public:
		explicit CClientFixture(ClientNetworkLib::CClientManager& network) : GameClient(network) {}
		void RequestSecondWorld()
		{
			// Production only submits a move after login. Exercise the same send and
			// response-policy transition without opening up a new gameplay command.
			CHECK(SendReqWorldMove(7, 0));
			const_cast<Game::CWorldMoveResponse&>(GetWorldMove()).OnSubmitted(7);
		}
	private:
		bool onConnect() noexcept override { return ReqLogin(L"407"); }
		void onGameDisconnected(bool, DWORD) noexcept override {}
	};
}

int main()
{
	const char* portText = std::getenv("TEST_PORT");
	if (!portText) portText = "";
	const char* end = portText + std::strlen(portText);
	unsigned short port{};
	const auto parsed = std::from_chars(portText, end, port);
	if (parsed.ec != std::errc{} || parsed.ptr != end || port == 0)
	{
		std::fputs("TEST_PORT must be a decimal port in 1..65535\n", stderr);
		return EXIT_FAILURE;
	}
	ClientNetworkLib::CClientManager network;
	ClientNetworkLib::SClientNetworkSettings settings;
	settings.m_packetMode = NetworkCommonLib::EPacketMode::Lan;
	CHECK(network.Init(settings));
	CClientFixture client(network);
	CHECK(client.Connect("127.0.0.1", port, 0x77, 5000));
	using State = Game::CWorldMoveResponse::EState;
	auto wait = [&](State state) {
		const auto deadline = GetTickCount64() + 5000;
		while (client.GetWorldMove().GetState() != state) { CHECK(GetTickCount64() < deadline); client.Tick(); Sleep(1); }
	};
	wait(State::Loading);
	CHECK(client.ConfigureSelfMovement(100, 0.1, -100, -100, 100, 100));
	CHECK(client.ReqWorldMoveCompletion());
	wait(State::Completed);
	CHECK(client.StartSelfMove(90, 20, false));
	CHECK(client.GetPendingMoveCount() == 1 && client.GetSelfMovement()->GetDestination());
	client.RequestSecondWorld();
	wait(State::Loading);
	CHECK(client.GetWorldMove().GetInstanceId() == 0x200000001ULL);
	CHECK(!client.GetSelfMovement() && client.GetPendingMoveCount() == 0);
	CHECK(!client.StartSelfMove(1, 2, false) && !client.StopSelfMove());
	// No Configure for B: completion must not instantiate A's configuration.
	CHECK(client.ReqWorldMoveCompletion());
	wait(State::Completed);
	CHECK(client.IsConnected() && !client.GetSelfMovement());
	network.Stop();
}
