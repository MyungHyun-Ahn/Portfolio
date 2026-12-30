#include "pch.h"
#include "Packet/Game/Custom/GameProtocol.h"
#include "CClientManager.h"
#include "CClient.h"
#include "GameClient.g.h"
#include "SClientNetworkSettings.h"
#include "Client/GameDataAll.g.h"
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
		using GameClient::m_skillState;
		using GameClient::GetObservedNextPoint;
		int m_inconsistencies = 0;
	private:
		void onObservedInconsistency(GameClientLib::EObservedInconsistency, std::uint64_t) noexcept override { ++m_inconsistencies; }
		bool onConnect() noexcept override { return RequestLogin(L"407"); }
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
	settings.m_packetMode = NetworkCommonLib::EPacketMode::Net;
	NetworkCommonLib::CEncryption::sm_packetKey = Game::kPacketKey;
	CHECK(network.Init(settings));
	CClientFixture client(network);
	CHECK(client.Connect("127.0.0.1", port, 0x77, 5000));
	using State = GameClientLib::CWorldEntryState::EState;
	auto wait = [&](State state) {
		const auto deadline = GetTickCount64() + 5000;
		while (client.GetWorldEntry().GetState() != state) { CHECK(GetTickCount64() < deadline); client.Tick(); Sleep(1); }
	};
	wait(State::Loading);
	const auto tables = GameData::Client::CGameDataTables::Load(std::getenv("TEST_CLIENT_DATA"));
	CHECK(tables);
	// 이 시험의 좌표는 모두 장애물이 없는 마을(1번) 안이다.
	CHECK(client.ConfigureWorldMovement(100, *GameData::Client::World::CMapTable::FindNavMesh(1)));
	CHECK(client.RequestWorldMoveCompletion());
	wait(State::Completed);
	CHECK(client.GetSelfHp() == 80 && client.GetSelfMaxHp() == 100);
	const auto* thrust = GameData::Client::Skill::CSkillTable::Find(3);
	const auto* bolt = GameData::Client::Skill::CSkillTable::Find(6);
	CHECK(thrust && bolt);
	CClientFixture other(network);
	CHECK(other.Connect("127.0.0.1", port, 0x77, 5000));
	const auto connectDeadline = GetTickCount64() + 5000;
	while (!other.IsConnected()) { CHECK(GetTickCount64() < connectDeadline); other.Tick(); Sleep(1); }
	CHECK(client.StartSelfMove(90, 20, false));
	CHECK(client.m_skillState.Use(*thrust, 10, {}, {}));
	CHECK(other.m_skillState.Use(*thrust, 10, {}, {}));
	CHECK(!other.m_skillState.Step(0.250));
	CHECK(client.m_skillState.GetRemainingCooldownMs(3) == 5000);
	CHECK(!client.StartSelfMove(90, 20, false));
	CHECK(client.GetPendingMoveCount() == 1 && client.GetSelfMovement()->GetDestination());

	// 맵 간 이동을 요청하면 응답 전까지 이전 맵의 입장 상태에 머문다. 새 이동·정지와 두 번째 요청은 보내지 않는다.
	CHECK(!client.RequestWorldMove(0));
	CHECK(client.RequestWorldMove(9));
	CHECK(client.GetWorldEntry().IsMovePending() && client.GetWorldEntry().GetState() == State::Completed);
	CHECK(!client.StartSelfMove(1, 2, false) && !client.StopSelfMove() && !client.RequestWorldMove(7));
	CHECK(client.GetPendingMoveCount() == 1 && client.GetSelfMovement()->GetDestination());

	// 거절: 대기 중에 온 이전 맵의 주변 통지는 반영되고, 거절 뒤에는 이전 맵에서 그대로 움직일 수 있다.
	{
		const auto deadline = GetTickCount64() + 5000;
		while (client.GetWorldEntry().IsMovePending()) { CHECK(GetTickCount64() < deadline); client.Tick(); Sleep(1); }
	}
	CHECK(client.GetWorldEntry().GetState() == State::Completed && client.GetWorldEntry().GetMapId() == 7);
	CHECK(client.m_skillState.IsMoveLockedBy(10) && client.m_skillState.SetCastOrigin(10, {5, 8}));
	CHECK(client.GetWorldEntry().GetInstanceId() == 0x100000001ULL);
	CHECK(client.GetObservedObjects().size() == 3 && client.GetObservedObjects().contains(77));
	// 목록 통지: 생성 셋(101~103) 중 둘은 제거 목록으로 사라지고, 이동 목록은 101에만 적용된다. 같은 목록에 든 내 이동은 건너뛴다.
	CHECK(client.GetObservedObjects().contains(101) && client.GetObservedObjects().at(101).m_nickname == L"b");
	CHECK(client.GetObservedObjects().at(101).m_xCm == 31 && client.GetObservedNextPoint(101)->m_xCm == 40);
	CHECK(client.GetSelfMovement()->GetPosition().m_xCm == -5 && client.GetSelfMovement()->GetDestination()->m_xCm == 90);
	CHECK(client.m_inconsistencies == 0);
	CHECK(client.GetSelfMovement() && client.GetSelfMovement()->GetDestination());
	CHECK(client.GetObservedObjects().at(88).m_hp == 0);
	// 주변 캐릭터의 체력은 단일 통지와 목록 통지 모두 스폰 내용에서 받는다. 내 체력은 그대로다.
	CHECK(client.GetObservedObjects().at(77).m_hp == 70 && client.GetObservedObjects().at(77).m_maxHp == 90);
	CHECK(client.GetObservedObjects().at(101).m_hp == 40 && client.GetObservedObjects().at(101).m_maxHp == 50);
	CHECK(client.GetSelfHp() == 80 && client.GetSelfMaxHp() == 100);
	CHECK(!client.StartSelfMove(50, 10, false));

	// 성공: 새 인스턴스의 Loading으로 넘어가며 이전 맵의 관찰 목록과 이동 상태를 비운다.
	CHECK(client.RequestWorldMove(7));
	wait(State::Loading);
	CHECK(!client.m_skillState.IsMoveLocked() && !client.m_skillState.SetCastOrigin(10, {}));
	CHECK(!client.m_skillState.Step(1) && client.m_skillState.GetRemainingCooldownMs(3) == 4000);
	CHECK(!client.GetWorldEntry().IsMovePending() && client.GetObservedObjects().empty());
	CHECK(client.GetWorldEntry().GetInstanceId() == 0x200000001ULL);
	CHECK(!client.GetSelfMovement() && client.GetPendingMoveCount() == 0);
	CHECK(!client.StartSelfMove(1, 2, false) && !client.StopSelfMove());
	// No Configure for B: completion must not instantiate A's configuration.
	CHECK(client.RequestWorldMoveCompletion());
	wait(State::Completed);
	CHECK(client.IsConnected() && !client.GetSelfMovement());
	// 맵을 옮기면 새로 받은 상태로 바뀐다.
	CHECK(client.GetSelfHp() == 60 && client.GetSelfMaxHp() == 120);
	CHECK(client.m_skillState.Use(*bolt, 11, {}, {}));
	client.Disconnect();
	const auto disconnectDeadline = GetTickCount64() + 5000;
	while (client.IsActive()) { CHECK(GetTickCount64() < disconnectDeadline); client.Tick(); Sleep(1); }
	CHECK(client.GetSelfHp() == 0 && client.GetSelfMaxHp() == 0);
	CHECK(client.m_skillState.CanUse(3) && client.m_skillState.CanUse(6));
	CHECK(!client.m_skillState.IsMoveLocked() && !client.m_skillState.Step(1));
	CHECK(other.IsConnected() && other.m_skillState.IsMoveLockedBy(10));
	CHECK(other.m_skillState.GetRemainingCooldownMs(3) == 4750 && other.m_skillState.Step(0.350));
	network.Stop();
}
