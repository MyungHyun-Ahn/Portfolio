#include "pch.h"
#include "Packet/Game/Custom/GameProtocol.h"
#include "CClientManager.h"
#include "CClient.h"
#include "GameClient.g.h"
#include "SClientNetworkSettings.h"
#include "Client/GameDataAll.g.h"
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <cstdlib>

namespace
{
	struct SSyncCall
	{
		GameCoreLib::Geometry::SCoord2D m_before;
		GameCoreLib::Geometry::SCoord2D m_synced;
		bool m_isApplied;
	};

	class CTestClient final : public Game::GameClient
	{
	public:
		explicit CTestClient(ClientNetworkLib::CClientManager& network) : GameClient(network) {}
		int m_moveStartRequests{};
		std::vector<GameData::EResultCode> m_moveStartResults;
		std::vector<SSyncCall> m_syncCalls;
		std::vector<std::pair<GameClientLib::EObservedInconsistency, std::uint64_t>> m_inconsistencies;
		std::vector<std::pair<std::uint64_t, SSyncCall>> m_corrections;	// m_isApplied 자리에 isStop을 담는다.
		std::vector<std::pair<std::uint64_t, bool>> m_observedPositions;	// 객체 ID와 isCorrection
		std::vector<std::uint64_t> m_spawnedIds;
		std::vector<std::uint64_t> m_despawnedIds;
	private:
		bool onConnect() noexcept override { return RequestLogin(L"407"); }
		void onGameDisconnected(bool, DWORD) noexcept override {}
		void onMoveStartRequested() noexcept override { ++m_moveStartRequests; }
		void onMoveStartResponse(GameData::EResultCode result) noexcept override { m_moveStartResults.push_back(result); }
		void onSelfMoveSync(GameCoreLib::Geometry::SCoord2D before, GameCoreLib::Geometry::SCoord2D synced,
			bool isApplied) noexcept override
		{
			m_syncCalls.push_back({before, synced, isApplied});
		}
		void onObservedSpawn(std::uint64_t id, const GameClientLib::SObservedObject&) noexcept override { m_spawnedIds.push_back(id); }
		void onObservedDespawn(std::uint64_t id) noexcept override { m_despawnedIds.push_back(id); }
		void onObservedInconsistency(GameClientLib::EObservedInconsistency kind, std::uint64_t id) noexcept override
		{
			m_inconsistencies.emplace_back(kind, id);
		}
		void onObservedPosition(std::uint64_t id, double, double, bool isCorrection) noexcept override
		{
			m_observedPositions.push_back({id, isCorrection});
		}
		void onObservedCorrection(std::uint64_t id, GameCoreLib::Geometry::SCoord2D simulated, GameCoreLib::Geometry::SCoord2D notified,
			bool isStop) noexcept override
		{
			m_corrections.push_back({id, {simulated, notified, isStop}});
		}
	};

	[[noreturn]] void Fail(const char* message)
	{
		std::fprintf(stderr, "SelfMovementTests: %s\n", message);
		std::fflush(stderr);
		std::_Exit(EXIT_FAILURE);
	}

	void Check(bool ok, const char* message)
	{
		if (!ok) Fail(message);
	}

	// 걸어서 도달한 좌표는 마지막 자리에 계산 오차가 있다.
	bool IsNear(GameCoreLib::Geometry::SCoord2D actual, GameCoreLib::Geometry::SCoord2D expected)
	{
		return GameCoreLib::Geometry::GetDistance(actual, expected) < 1e-9;
	}

	template<typename Predicate>
	void Wait(CTestClient& client, const char* timeoutMessage, Predicate ready)
	{
		const auto deadline = GetTickCount64() + 5000;
		while (!ready())
		{
			if (GetTickCount64() >= deadline) Fail(timeoutMessage);
			client.Tick();
			Sleep(1);
		}
	}
}

// 가운데가 막힌 땅(SelfMovementWire.py의 RING)에서 장애물을 돌아간다. 상대는 같은 파일의 path()다.
// 초속 1000 cm로 1초씩 걸으므로 스텝마다 구간 하나를 끝낸다.
static void CheckPath(ClientNetworkLib::CClientManager& network, USHORT port)
{
	GameCoreLib::Navigation::CNavMesh navMesh;
	Check(navMesh.Load(std::getenv("TEST_NAVMESH"), 7), "ring navmesh failed to load");
	CTestClient client(network);
	Check(client.Connect("127.0.0.1", port, 0x77, 5000), "path client connect failed");
	using State = GameClientLib::CWorldEntryState::EState;
	using Step = GameClientLib::EMovementStep;
	Wait(client, "path client: Loading", [&]() { return client.GetWorldEntry().GetState() == State::Loading; });
	Check(client.ConfigureWorldMovement(1000.0, navMesh) && client.RequestWorldMoveCompletion(), "path client: configuration");
	Wait(client, "path client: Completed", [&]() { return client.GetWorldEntry().GetState() == State::Completed; });
	const auto isAt = [&](double x, double y)
	{
		return IsNear(client.GetSelfMovement()->GetPosition(), {x, y});
	};
	const auto waitForReplies = [&]() { Wait(client, "path client: replies", [&]() { return client.GetPendingMoveCount() == 0; }); };
	const auto& path = client.GetSelfMovement()->GetPath();

	// 1. 꺾이는 점마다 다음 구간을 보낸다. 앞 구간의 거절은 무시하고, 보정된 자리에서도 남은 길을 그대로 간다.
	Check(client.StartSelfMove(2500, 1400, false) && path.size() == 3 && client.m_moveStartRequests == 1, "first segment");
	Check(client.StepSelfMovement(1) == Step::Moving && isAt(1000, 1000), "first corner");
	Check(client.m_moveStartRequests == 2 && client.GetPendingMoveCount() == 2 && path.size() == 2, "second segment was not requested");
	waitForReplies();
	Check(isAt(1100, 1000) && path.size() == 2, "correction dropped the remaining path");
	Check(client.StepSelfMovement(1) == Step::Moving && isAt(2000, 1000) && client.m_moveStartRequests == 3, "second corner");
	waitForReplies();
	Check(client.StepSelfMovement(1) == Step::Arrived && isAt(2500, 1400) && path.empty(), "arrival");

	// 2. 마지막 요청이 거절되면 남은 길을 버린다.
	Check(client.StartSelfMove(500, 1400, false), "move back");
	waitForReplies();
	Check(isAt(2400, 1300) && path.empty() && client.StepSelfMovement(1) == Step::Idle, "rejection kept the path");

	// 3. 맵 이동의 응답을 기다리는 동안 꺾이는 점에 닿으면 거기서 멈춘다. 도착이 아니다.
	Check(client.StartSelfMove(500, 1400, false), "move before the map request");
	waitForReplies();
	Check(client.RequestWorldMove(9) && client.StepSelfMovement(1) == Step::Interrupted, "corner while the map move is pending");
	Check(isAt(2000, 1000) && path.empty() && client.GetPendingMoveCount() == 0, "segment requested while the map move is pending");
	Wait(client, "path client: monster", [&]() { return client.GetObservedObjects().contains(55); });

	// 4. 돌아서 접근하는 동안에는 대상이 그대로면 갱신할 때마다 다시 요청하지 않는다. 정지는 남은 길을 버린다.
	client.SetApproach(0, 0);
	Check(client.RequestSkillOrApproach(1, 55), "approach");
	const auto refresh = [&](int requests)
	{
		waitForReplies();
		client.StepApproach();
		client.StepApproach();
		std::uint64_t target{};
		return client.GetApproachTarget(target) && target == 55 && client.m_moveStartRequests == requests;
	};
	Check(refresh(6), "approach repeated the first segment");
	Check(client.StepSelfMovement(1) == Step::Moving && isAt(1000, 1000) && refresh(7), "approach repeated the second segment");
	Check(client.StopSelfMove() && path.empty(), "stop kept the path");

	// 5. 장애물 안을 누르면 가장 가까운 땅으로 간다.
	Check(client.StartSelfMove(1500, 1100, false) && path.size() == 1 && path.front().m_yCm == 1000, "click inside the obstacle");

	// 6. 걷다가 다시 누르면 서버에 알린 정수 좌표에서 출발한다. 서버와 같은 직선 위를 걸어야 다음 요청이 막히지 않는다.
	Check(client.StepSelfMovement(0.0333) == Step::Moving && isAt(1033.3, 1000), "walk to a fractional position");
	Check(client.StartSelfMove(1500, 1100, false) && isAt(1033, 1000), "walking started off the notified position");
	Wait(client, "path client: disconnect", [&]() { return !client.GetSelfMovement(); });
}

int main(void)
{
	ClientNetworkLib::CClientManager network;
	ClientNetworkLib::SClientNetworkSettings settings;
	settings.m_packetMode = NetworkCommonLib::EPacketMode::Net;
	NetworkCommonLib::CEncryption::sm_packetKey = Game::kPacketKey;
	Check(network.Init(settings), "network.Init(settings) failed");
	CTestClient client(network);
	const char* portText = std::getenv("TEST_PORT");
	Check(portText != nullptr, "TEST_PORT missing");
	char* end = nullptr;
	const long port = std::strtol(portText, &end, 10);
	Check(*end == '\0' && port > 0 && port <= 65535, "invalid TEST_PORT");
	Check(client.Connect("127.0.0.1", static_cast<USHORT>(port), 0x77, 5000), "connect failed");
	using State = GameClientLib::CWorldEntryState::EState;
	Wait(client, "timed out waiting for Loading", [&]() { return client.GetWorldEntry().GetState() == State::Loading; });
	// 데이터로 설정하는 경로: 테이블을 로드하기 전에는 실패하고, 로드한 뒤에는 현재 맵(7)이 클라이언트 데이터에 없어 실패한다.
	Check(!client.ConfigureWorldMovement(), "configured from data before the client tables were loaded");
	const auto upGameData = GameData::Client::CGameDataTables::Load(std::getenv("TEST_CLIENT_DATA"));
	Check(upGameData != nullptr, "client game data failed to load");
	const auto* pStats = GameData::Client::Player::CCharacterBaseStatsTable::FindDefault();
	Check(pStats != nullptr && pStats->GetMoveSpeedCmPerSecond() > 0, "default character stats row missing");
	Check(!client.ConfigureWorldMovement(), "configured from data for a map missing in the client data");
	// 아래 좌표는 모두 장애물이 없는 마을(1번) 안이다.
	Check(client.ConfigureWorldMovement(100.0, *GameData::Client::World::CMapTable::FindNavMesh(1)), "self movement configuration failed");
	Check(!client.GetSelfMovement(), "movement exists before world entry completed");
	Check(client.RequestWorldMoveCompletion(), "world move completion request failed");
	Wait(client, "timed out waiting for Completed", [&]() { return client.GetWorldEntry().GetState() == State::Completed; });
	auto position = [&](int x, int y) {
		Check(client.GetSelfMovement().has_value(), "expected self movement to exist");
		const auto pos = client.GetSelfMovement()->GetPosition();
		if (!IsNear(pos, GameCoreLib::Geometry::ToCoord2D({x, y})))
		{
			std::fprintf(stderr, "Expected (%d, %d), got (%.17g, %.17g)\n", x, y, pos.m_xCm, pos.m_yCm);
			Fail("position mismatch");
		}
	};
	auto stepTo = [&](int x, int y) {
		(void)client.StepSelfMovement(0.1);
		position(x, y);
	};
	auto waitForReplies = [&]() {
		Wait(client, "timed out waiting for movement replies", [&]() { return !client.GetSelfMovement() || client.GetPendingMoveCount() == 0; });
		Check(client.GetSelfMovement().has_value(), "disconnected before movement replies arrived");
	};
	const auto nearbyId = 0x100000007ULL;
	const auto& objects = client.GetObservedObjects();
	const auto isObjectAt = [&](std::uint64_t id, double x, double y)
	{
		return IsNear({objects.at(id).m_xCm, objects.at(id).m_yCm}, {x, y});
	};
	Check(objects.size() == 2 && objects.at(nearbyId).m_xCm == -30 && objects.at(nearbyId).m_yCm == 17,
		"awaiting-completion move start did not commit server start");
	Check(objects.at(7).m_xCm == 8 && objects.at(7).m_yCm == 3, "aliased nearby ID");
	const std::vector<std::pair<std::uint64_t, bool>> expectedPositions{{nearbyId, true}, {7, false}};
	Check(client.m_observedPositions == expectedPositions, "walking to the start was reported as a correction");
	client.StepNearbyMovement(0.1);
	Check(isObjectAt(nearbyId, -20, 17) && isObjectAt(7, 8, 13), "first observed movement step");
	client.StepNearbyMovement(0.1);
	client.StepNearbyMovement(0.1);
	Check(isObjectAt(7, 8, 18) && isObjectAt(nearbyId, 0, 17), "moving spawn overshot or stopped early");
	position(-5, 2);
	Check(client.GetPendingMoveCount() == 0, "expected pending move count: 0");

	// Both branches receive the obsolete start correction. Only the second
	// receives a correction for the stop itself, before its acknowledgement.
	auto startThenStop = [&](int stopX, int finalX, int finalY) {
		Check(client.StartSelfMove(65, 2, false), "StartSelfMove(65, 2) failed");
		Check(client.GetPendingMoveCount() == 1, "expected pending move count: 1");
		stepTo(stopX, 2);
		Check(client.StopSelfMove(), "StopSelfMove() failed");
		Check(client.GetPendingMoveCount() == 2, "expected pending move count: 2");
		stepTo(stopX, 2);
		waitForReplies();
		position(finalX, finalY);
		stepTo(finalX, finalY); // Correction must not restart a stopped command.
	};
	startThenStop(5, 5, 2);
	client.StepNearbyMovement(0.1);
	Check(objects.size() == 1 && objects.at(nearbyId).m_xCm == -11 && objects.at(nearbyId).m_yCm == -9,
		"stop or despawn was not retained");
	startThenStop(15, 20, -8);

	Check(client.StartSelfMove(30, -8, false), "StartSelfMove(30, -8) failed");
	// 누르고 있는 동안의 주기 전송은 응답이 남아 있으면 보내지 않는다.
	Check(!client.StartSelfMove(90, -8, true), "held sample sent while a reply is pending");
	Check(client.GetPendingMoveCount() == 1 && client.GetSelfMovement()->GetDestination()->m_xCm == 30,
		"rejected held sample changed the pending count or destination");
	stepTo(30, -8);
	Check(!client.GetSelfMovement()->GetDestination(), "destination still set after arrival");
	Check(client.GetPendingMoveCount() == 1, "expected pending move count: 1");
	waitForReplies();
	position(10, -8);
	stepTo(20, -8);
	stepTo(30, -8);
	Check(!client.GetSelfMovement()->GetDestination(), "destination still set after arrival");

	// 응답을 모두 받은 뒤에는 주기 전송도 보낸다. 바로 뒤의 클릭은 응답을 기다리지 않는다.
	Check(client.StartSelfMove(80, -8, true), "held sample rejected with no pending reply");
	stepTo(40, -8);
	Check(client.StartSelfMove(40, 22, false), "StartSelfMove(40, 22) failed");
	Check(client.GetPendingMoveCount() == 2, "expected pending move count: 2");
	stepTo(40, 2);
	waitForReplies();
	position(40, 2);
	stepTo(40, 12);
	stepTo(40, 22);
	Check(!client.GetSelfMovement()->GetDestination(), "destination still set after arrival");

	// 훅: 응답 결과를 그대로 넘기고, 내 캐릭터의 보정만 적용 전 위치·서버 위치·적용 여부와 함께 넘긴다.
	using GameData::EResultCode;
	const std::vector<EResultCode> expectedResults{EResultCode::Success, EResultCode::Success, EResultCode::Success,
		EResultCode::Rejected, EResultCode::Success};
	Check(client.m_moveStartResults == expectedResults, "move start response hook results");
	const SSyncCall expectedSyncs[]{{{5, 2}, {-70, 40}, false}, {{15, 2}, {-70, 40}, false}, {{15, 2}, {20, -8}, true},
		{{30, -8}, {10, -8}, true}, {{40, 2}, {-60, -50}, false}};
	Check(client.m_syncCalls.size() == std::size(expectedSyncs), "self move sync hook count");
	for (size_t index = 0; index < std::size(expectedSyncs); ++index)
	{
		const auto& actual = client.m_syncCalls[index];
		const auto& expected = expectedSyncs[index];
		Check(IsNear(actual.m_before, expected.m_before) &&
			actual.m_synced.m_xCm == expected.m_synced.m_xCm && actual.m_synced.m_yCm == expected.m_synced.m_yCm &&
			actual.m_isApplied == expected.m_isApplied, "self move sync hook arguments");
	}

	// 시야 훅: 보이는 객체의 이동 통지는 적용 전 시뮬레이션 좌표와 통지 좌표를, 모순 통지는 종류와 ID를 넘긴다.
	using GameClientLib::EObservedInconsistency;
	const std::vector<std::pair<EObservedInconsistency, std::uint64_t>> expectedInconsistencies{
		{EObservedInconsistency::UnknownMove, 7}, {EObservedInconsistency::UnknownMove, 7},
		{EObservedInconsistency::UnknownDespawn, 7}, {EObservedInconsistency::DuplicateSpawn, nearbyId}};
	Check(client.m_inconsistencies == expectedInconsistencies, "observed inconsistency hook calls");
	// 스킬 효과의 입장과 퇴장도 다른 객체처럼 훅으로 알린다. 같은 객체의 퇴장은 위 모순 목록에 없고 목록에서 빠진다.
	const std::uint64_t areaEffectId = 9200000001ULL;
	const std::uint64_t projectileId = 9200000002ULL;
	const auto has = [](const std::vector<std::uint64_t>& ids, std::uint64_t id)
	{
		return std::find(ids.begin(), ids.end(), id) != ids.end();
	};
	Check(has(client.m_spawnedIds, nearbyId) && has(client.m_spawnedIds, areaEffectId) && has(client.m_spawnedIds, projectileId),
		"skill effect spawn did not reach the spawn hook");
	Check(has(client.m_despawnedIds, areaEffectId) && has(client.m_despawnedIds, projectileId) &&
		!objects.contains(areaEffectId) && !objects.contains(projectileId), "skill effect despawn was not applied");
	const std::pair<std::uint64_t, SSyncCall> expectedCorrections[]{
		{nearbyId, {{1, 4}, {-30, 17}, false}}, {7, {{8, 3}, {8, 5}, false}}, {nearbyId, {{0, 17}, {-11, -9}, true}}};
	Check(client.m_corrections.size() == std::size(expectedCorrections), "observed correction hook count");
	for (size_t index = 0; index < std::size(expectedCorrections); ++index)
	{
		const auto& [actualId, actual] = client.m_corrections[index];
		const auto& [expectedId, expected] = expectedCorrections[index];
		Check(actualId == expectedId && IsNear(actual.m_before, expected.m_before) && actual.m_synced.m_xCm == expected.m_synced.m_xCm &&
			actual.m_synced.m_yCm == expected.m_synced.m_yCm && actual.m_isApplied == expected.m_isApplied,
			"observed correction hook arguments");
	}

	Check(client.StartSelfMove(0, 22, false), "StartSelfMove(0, 22) failed");
	Check(client.GetPendingMoveCount() == 1, "expected pending move count: 1");
	stepTo(30, 22);
	waitForReplies();
	position(18, 12);
	Check(!client.GetSelfMovement()->GetDestination(), "final rejected start retained its destination");
	stepTo(18, 12);

	Check(client.StartSelfMove(0, 22, false), "new click after rejection failed");
	Check(client.GetPendingMoveCount() == 1, "expected only the new click pending");
	Wait(client, "timed out waiting for disconnect", [&]() { return !client.GetSelfMovement(); });
	Check(client.GetPendingMoveCount() == 0, "expected pending move count: 0");
	CheckPath(network, static_cast<USHORT>(port));
	network.Stop();
}
