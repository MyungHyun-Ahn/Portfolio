#include "GameClientFacade.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <limits>
#include <string_view>
#include <thread>

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "line %d: %s\n", __LINE__, #expr); std::exit(1); } } while (false)

namespace
{
	using namespace GameClientLib;
	class CNearby final : public IGameClientListener
	{
	public:
		int m_casts{};
		int m_activations{};
		void Spawn(unsigned long long, int, int, const wchar_t*, unsigned int, unsigned int) override
		{
		}
		void HpChanged(unsigned long long, unsigned int) override
		{
		}
		void SpawnMonster(unsigned long long, int, int, unsigned int, unsigned int, unsigned int) override {}
		int m_areas{};
		void SpawnAreaEffect(unsigned long long id, unsigned int skill, const SSkillArea& area) override
		{
			CHECK(id == 700 + skill && area.x == -120 && area.y == 45);
			CHECK(skill == 8 + m_areas);
			if (skill == 8)
			{
				CHECK(area.shape == EAreaShape::Circle && area.radius == 300);
			}
			else if (skill == 9)
			{
				CHECK(area.shape == EAreaShape::Cone && area.dx == 0 && area.dy == -1);
			}
			else
			{
				CHECK(area.shape == EAreaShape::Rectangle && area.dx == 1 && area.dy == 0);
			}
			++m_areas;
		}
		void SpawnProjectile(unsigned long long, int, int, unsigned long long, unsigned int) override {}
		void Despawn(unsigned long long) override {}
		void Move(unsigned long long, double, double, bool, double, double) override {}
		void SkillRejected(unsigned int, unsigned int) override {}
		void SkillHit(unsigned long long, unsigned int, unsigned long long, unsigned int, unsigned int) override {}
		void SkillCastStarted(unsigned long long, unsigned int, double, double, double, double) override { ++m_casts; }
		void SkillCastOriginChanged(unsigned long long, unsigned int, double, double) override {}
		void SkillActivated(unsigned long long, unsigned int, double, double, double, double) override { ++m_activations; }
		void Clear() override {}
	};

	template<class T>
	void Pump(IGameClient& login, CNearby& nearby, T done)
	{
		const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
		while (!done())
		{
			CHECK(std::chrono::steady_clock::now() < deadline);
			login.Tick(&nearby, 0);
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
		}
	}
}

int main(void)
{
	using namespace GameClientLib;
	const std::string_view scenario(std::getenv("TEST_CASE"));
	CHECK(LoadGameData(std::filesystem::path(std::getenv("TEST_CLIENT_DATA")).c_str()));
	auto* login = CreateGameClient("127.0.0.1", static_cast<unsigned short>(std::atoi(std::getenv("TEST_PORT"))));
	CHECK(login && !login->ConfigureApproach(std::numeric_limits<double>::quiet_NaN(), .5));
	CHECK(!login->ConfigureApproach(0, std::numeric_limits<double>::infinity()));
	CHECK(login->ConfigureApproach(30, .5));
	CHECK(!login->ConfigureApproach(-1, .5) && !login->ConfigureApproach(0, 0));
	CNearby nearby;
	unsigned int map{}, hp{}, maxHp{};
	unsigned long long instance{}, target{};
	CHECK(login->SubmitLogin(L"407"));
	Pump(*login, nearby, [&]() { return login->GetApprovedWorld(map, instance); });
	CHECK(login->ConfigureMovement(map) && login->RequestWorldMoveCompletion());
	Pump(*login, nearby, [&]() { return login->GetObservedHp(56, hp, maxHp); });
	if (scenario == "areas")
		{
			CHECK(nearby.m_areas == 3);
			CHECK(!login->RequestSkill(&nearby, 10, 0, 0, 0));
			CHECK(login->RequestSkill(&nearby, 10, 0, 1500, -200));
			CHECK(login->RequestWorldMove(2));
			Pump(*login, nearby, [&]() { return !login->IsWorldMovePending(); });
			DestroyGameClient(login);
			UnloadGameData();
			return 0;
		}
		CHECK(!login->GetApproachTarget(target));
		CHECK(!login->RequestSkillOrApproach(&nearby, 2, 55));
	CHECK(!login->RequestSkillOrApproach(&nearby, 1, 99));
	CHECK(login->RequestSkillOrApproach(&nearby, 1, 55));
	if (scenario == "near")
	{
		CHECK(!login->GetApproachTarget(target));
		login->Tick(&nearby, .4);
		// 잠금은 승인 응답부터 센다. 응답을 받은 뒤 잠금(300 ms)이 지나면 풀리고 쿨타임은 남는다.
		CHECK(login->IsMoveLocked());
		Pump(*login, nearby, [&]() { return login->GetObservedHp(57, hp, maxHp); });
		login->Tick(&nearby, .3);
		CHECK(!login->IsMoveLocked() && !login->RequestSkillOrApproach(&nearby, 1, 56));
	}
	else
	{
		CHECK(login->GetApproachTarget(target) && target == 55);
		CHECK(login->RequestSkillOrApproach(&nearby, 1, 55));
		if (scenario == "far" || scenario == "far_rejected")
		{
			// 예측 위치로는 사거리 안이지만 접근 이동의 응답 전이므로 정지·스킬을 보내지 않는다. 피어는 응답을 늦게 보낸다.
			login->StepMovement(&nearby, .1);
			CHECK(login->GetApproachTarget(target) && nearby.m_casts == 0);
			Pump(*login, nearby, [&]() { return !login->GetApproachTarget(target); });
		}
		else if (scenario == "moving")
		{
			Pump(*login, nearby, [&]() { return login->GetObservedHp(57, hp, maxHp); });
			login->StepMovement(&nearby, .25);
			login->Tick(&nearby, .25);
			CHECK(login->GetPendingMoveCount() == 0);
			login->StepMovement(&nearby, .25);
			login->Tick(&nearby, .25);
			Pump(*login, nearby, [&]() { return login->GetPendingMoveCount() == 0; });
			login->Tick(&nearby, 1);
			login->StepMovement(&nearby, 1);
		}
		else if (scenario == "click")
		{
			CHECK(login->StartSelfMove(-100, 0, false));
		}
		else if (scenario == "held")
		{
			CHECK(!login->StartSelfMove(-100, 0, true));
		}
		else if (scenario == "space")
		{
			CHECK(login->StopSelfMove());
		}
		else if (scenario == "skill" || scenario == "invalid_skill")
		{
			CHECK(login->RequestSkill(&nearby, scenario == "skill" ? 5 : 0, 0, 0, 0) == (scenario == "skill"));
		}
		else if (scenario == "sessions")
		{
			const auto port = static_cast<unsigned short>(std::atoi(std::getenv("TEST_PORT")));
			auto* second = CreateGameClient("127.0.0.1", port);
			CHECK(second && second->ConfigureApproach(0, .1) && second->SubmitLogin(L"408"));
			CNearby secondNearby;
			Pump(*second, secondNearby, [&]() { return second->GetApprovedWorld(map, instance); });
			CHECK(second->ConfigureMovement(map) && second->RequestWorldMoveCompletion());
			Pump(*second, secondNearby, [&]() { return second->GetObservedHp(56, hp, maxHp); });
			CHECK(!second->GetApproachTarget(target));
			CHECK(second->RequestSkillOrApproach(&secondNearby, 1, 56));
			CHECK(!second->GetApproachTarget(target) && secondNearby.m_activations == 1);
			second->CancelApproach();
			CHECK(login->GetApproachTarget(target) && target == 55);
			CHECK(second->RequestWorldMove(2));
			Pump(*second, secondNearby, [&]() { return !second->IsWorldMovePending(); });
			DestroyGameClient(second);
			login->CancelApproach();
		}
		else if (scenario == "reconnect")
		{
			auto checkUpdatedApproach = [&]() {
				CHECK(login->RequestSkillOrApproach(&nearby, 1, 56));
				Pump(*login, nearby, [&]() { return login->GetObservedHp(57, hp, maxHp); });
				login->Tick(&nearby, .05);
				CHECK(login->GetPendingMoveCount() == 0);
				login->Tick(&nearby, .05);
				CHECK(login->GetPendingMoveCount() == 1);
				Pump(*login, nearby, [&]() { return !login->GetApproachTarget(target); });
			};
			CHECK(login->ConfigureApproach(10, .1));
			CHECK(!login->ConfigureApproach(30, 0));
			checkUpdatedApproach();
			Pump(*login, nearby, [&]() { return login->GetLoginPhase() == ELoginPhase::Failed; });
			CHECK(!login->GetApproachTarget(target) && login->GetPendingMoveCount() == 0);
			CHECK(!login->ConfigureApproach(-1, .5) && login->SubmitLogin(L"407"));
			Pump(*login, nearby, [&]() { return login->GetApprovedWorld(map, instance); });
			CHECK(login->ConfigureMovement(map) && login->RequestWorldMoveCompletion());
			Pump(*login, nearby, [&]() { return login->GetObservedHp(56, hp, maxHp); });
			CHECK(!login->GetApproachTarget(target) && login->GetPendingMoveCount() == 0);
			checkUpdatedApproach();
		}
		else if (scenario == "blocked")
		{
			login->CancelApproach();
		}
		else if (scenario == "replace")
		{
			CHECK(login->RequestSkillOrApproach(&nearby, 1, 56));
			Pump(*login, nearby, [&]() { return login->GetPendingMoveCount() == 0; });
			CHECK(login->GetApproachTarget(target) && target == 56);
			login->StepMovement(&nearby, 2);
		}
		else if (scenario == "casting")
		{
			CHECK(login->RequestSkill(&nearby, 3, 0, -500, 0));
			CHECK(!login->RequestSkillOrApproach(&nearby, 1, 56));
		}
		else if (scenario == "map" || scenario == "entry_rejected")
		{
			CHECK(login->RequestWorldMove(2));
			CHECK(!login->GetApproachTarget(target));
			CHECK(!login->RequestSkillOrApproach(&nearby, 1, 56));
			Pump(*login, nearby, [&]() { return !login->IsWorldMovePending(); });
			if (scenario == "entry_rejected")
			{
				CHECK(login->ConfigureMovement(2) && login->RequestWorldMoveCompletion());
				Pump(*login, nearby, [&]() { return login->IsEntryRejected(); });
				CHECK(!login->RequestSkillOrApproach(&nearby, 1, 56));
			}
		}
		else
		{
			Pump(*login, nearby, [&]() { return !login->GetApproachTarget(target); });
			if (scenario == "disconnect")
			{
				CHECK(login->GetLoginPhase() == ELoginPhase::Failed);
			}
		}
		login->Tick(&nearby, 0);
		CHECK(!login->GetApproachTarget(target));
	}
	login->StepMovement(&nearby, 3);
	login->Tick(&nearby, 3);
	const int expected = scenario == "near" || scenario == "far" || scenario == "moving" || scenario == "replace" ||
		scenario == "skill" ? 1 : scenario == "reconnect" ? 2 : 0;
	CHECK(nearby.m_casts == expected + (scenario == "casting") && nearby.m_activations == expected + (scenario == "casting"));
	if (scenario != "disconnect" && scenario != "entry_rejected" && scenario != "fallen")
	{
		// 마지막 요청의 응답까지 기다려 비동기 송신 전체를 피어가 검사하게 한다.
		CHECK(login->RequestWorldMove(2));
		Pump(*login, nearby, [&]() { return !login->IsWorldMovePending(); });
	}
	DestroyGameClient(login);
	UnloadGameData();
}
