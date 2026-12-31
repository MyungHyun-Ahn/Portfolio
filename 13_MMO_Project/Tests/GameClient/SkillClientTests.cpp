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
#include <new>

namespace { thread_local bool failNextAllocation{}; }
void* operator new(std::size_t size)
{
	if (failNextAllocation) { failNextAllocation = false; throw std::bad_alloc(); }
	if (void* p = std::malloc(size ? size : 1)) return p;
	throw std::bad_alloc();
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }


// 릴리스 빌드에서도 요청 실행과 실패 진단을 유지한다.
#define CHECK(expression) do { if (!(expression)) { std::fprintf(stderr, "SkillClientTests:%d: %s\n", __LINE__, #expression); std::exit(EXIT_FAILURE); } } while (false)

namespace
{
	class CClientFixture final : public Game::GameClient
	{
	public:
		explicit CClientFixture(ClientNetworkLib::CClientManager& network) : GameClient(network) {}
		using GameClient::m_skillState;
		using GameClient::GetObservedNextPoint;
		using Point = GameCoreLib::Geometry::SCoord2D;
		int starts{}, fires{}, origins{}, responses{}, casts{}, skills{}, hits{}, missingCasters{}, missingHits{}, missingHpChanges{};
		int walkingCasts{}, selfHits{}, deaths{}, revives{}, reviveRejections{};
		Point origin{}, aim{};
		void onObservedSpawn(uint64_t id, const GameClientLib::SObservedObject&) noexcept override { CHECK(id != 711); }
		void onSelfSkillCast(uint32_t, uint32_t, Point o, Point a) noexcept override { ++starts; origin=o; aim=a; }
		void onSelfSkill(uint32_t, Point o, Point a) noexcept override { CHECK(starts == fires+1); ++fires; origin=o; aim=a; }
		void onSelfSkillCastOrigin(uint32_t id, Point o) noexcept override { CHECK(((id==7 && o.m_xCm==12) || (id==6 && o.m_xCm==32)) && o.m_yCm==14); ++origins; }
		void onSkillResponse(GameData::EResultCode result, uint32_t, uint32_t id) noexcept override {
			using R = GameData::EResultCode;
			constexpr R expected[]{R::UnknownSkill, R::SkillCooldown, R::SkillOutOfRange, R::Rejected, R::Rejected,
				R::Success, R::SkillOutOfRange, R::Success, R::Success, R::Success};
			if (responses >= 10)
			{
				// 이동 잠금 스킬 응답 3개(2, 3, 2번 스킬) 뒤에 5번, 6번 스킬의 승인이 온다.
				constexpr uint32_t laterSkills[]{2, 3, 2, 5, 6};
				CHECK(responses < 15 && id == laterSkills[responses - 10] && result == R::Success);
				++responses;
				return;
			}
			CHECK(responses < 10 && result == expected[responses]);
			CHECK(id == (responses < 8 ? 1u : 7u)); ++responses;
		}
		void onObservedSkillCast(uint64_t caster, uint32_t id, Point o, Point a) noexcept override {
			if (caster != 55)
			{
				// 걷던 57은 이동 잠금이 없는 4번을, 걷던 56은 잠금이 있는 물기(100001)를 시전한다.
				// 시전을 알릴 때 56은 이미 시전 좌표에 서 있어야 한다.
				const auto& object = GetObservedObjects().at(caster);
				const bool isStanding = object.m_xCm == o.m_xCm && object.m_yCm == o.m_yCm && !GetObservedNextPoint(caster);
				CHECK((caster == 57 && id == 4 && !isStanding) || (caster == 56 && id == 100001 && isStanding));
				++walkingCasts;
				return;
			}
			CHECK(caster==55 && id==4 && o.m_xCm==-4 && a.m_yCm==13); ++casts;
		}
		void onObservedSkill(uint64_t caster, uint32_t id, Point o, Point a) noexcept override {
			CHECK(caster==55 && id==4 && o.m_yCm==7 && a.m_xCm==11); ++skills;
		}
		void onObservedSkillHit(uint64_t caster, uint32_t id, uint64_t target, uint32_t damage, uint32_t hp) noexcept override {
			if (target == 23)
			{
				// 내가 맞으면 내 체력을 바꾼 뒤 알린다. 처음은 97이 남고, 마지막 두 번은 0이다.
				CHECK(caster == 56 && id == 100001 && GetSelfHp() == hp);
				CHECK(selfHits == 0 ? damage == 3 && hp == 97 : damage == 99 && hp == 0 && IsSelfDead());
				++selfHits;
				return;
			}
			if (id == 6)
			{
				CHECK(caster == 23 && target == 80 && damage == 25 && hp == 75 && GetObservedObjects().at(target).m_hp == hp);
				++hits;
				return;
			}
			CHECK(caster==999 && id==1 && GetObservedObjects().at(target).m_hp==hp);
			CHECK((target==56 && damage==30 && hp==70) || (target==55 && damage==100 && hp==0)); ++hits;
		}
		void onSelfDeath() noexcept override
		{
			// 죽은 것을 알릴 때는 이미 걷던 자리에 서 있다.
			constexpr double deathXCm[]{42, 60, 5, 0};
			CHECK(IsSelfDead() && GetSelfMovement()->GetPosition().m_xCm == deathXCm[deaths] && !GetSelfMovement()->GetDestination());
			++deaths;
		}
		void onReviveResponse(GameData::EResultCode result) noexcept override
		{
			// 응답을 알릴 때는 이미 살아났거나(성공) 아직 죽어 있다(거절).
			const bool isRevived = result == GameData::EResultCode::Success;
			CHECK(IsSelfDead() == !isRevived);
			++(isRevived ? revives : reviveRejections);
		}
		void onObservedInconsistency(GameClientLib::EObservedInconsistency kind,uint64_t id) noexcept override {
			if (kind==GameClientLib::EObservedInconsistency::UnknownSkillCaster && id==999) ++missingCasters;
			else if (kind==GameClientLib::EObservedInconsistency::UnknownHpChange && id==777) ++missingHpChanges;
			else { CHECK(kind==GameClientLib::EObservedInconsistency::UnknownSkillHit && id==777); ++missingHits; }
		}
	private:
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
	auto pump = [&](auto done) {
		const auto deadline = GetTickCount64()+5000;
		while (!done()) { CHECK(GetTickCount64()<deadline); client.Tick(); Sleep(1); }
	};
	const auto tables = GameData::Client::CGameDataTables::Load(std::getenv("TEST_CLIENT_DATA"));
	CHECK(tables);
	wait(State::Loading);
	CHECK(!client.RequestSkill(1,55,0,0));
	// 이 시험의 좌표는 모두 장애물이 없는 마을(1번) 안이다.
	CHECK(client.ConfigureWorldMovement(100, *GameData::Client::World::CMapTable::FindNavMesh(1)));
	CHECK(client.RequestWorldMoveCompletion());
	wait(State::Completed);
	if (std::getenv("TEST_BAD_AREA"))
	{
		CHECK(client.RequestSkill(4, 0, 200, -100));
		pump([&]() { return !client.IsActive(); });
		CHECK(client.GetObservedObjects().empty());
		network.Stop();
		return 0;
	}
	pump([&]{return client.GetObservedObjects().size()==3;});
	// 몬스터(55)는 Monster 표의 속도로, 캐릭터(57)는 ConfigureWorldMovement로 정한 캐릭터 속도로 움직인다.
	CHECK(client.GetObservedObjects().at(55).m_moveSpeedCmPerSecond == GameData::Client::Monster::CMonsterTable::Find(1)->GetMoveSpeedCmPerSec());
	CHECK(client.GetObservedObjects().at(57).m_moveSpeedCmPerSecond == 100);
	std::uint64_t target{};
	double remaining{}, total{};
	CHECK(client.FindSkillTarget(1, 291, 0, target) && target == 55);
	CHECK(!client.FindSkillTarget(2, 0, 0, target));
	CHECK(client.GetSkillCooldown(1, remaining, total) && remaining == 0 && total == .8);
	for (auto id : {0, 2, 6}) CHECK(!client.RequestSkill(id,55,0,0));
	for (auto target : {0, 56, 57}) CHECK(!client.RequestSkill(1,target,0,0));
	CHECK(client.StartSelfMove(80,0,false));
	failNextAllocation = true;
	CHECK(!client.RequestSkill(7,55,-99,-99));
	CHECK(!failNextAllocation && client.m_skillState.CanUse(7) && !client.m_skillState.IsMoveLocked());
	CHECK(client.starts==0 && client.fires==0 && client.GetSelfMovement()->GetDestination());
	CHECK(client.RequestSkill(1,55,-99,-99));
	CHECK(client.GetSkillCooldown(1, remaining, total) && remaining == total);
	CHECK(client.starts==1 && client.fires==1 && client.origin.m_xCm==0 && client.aim.m_xCm==290);
	CHECK(!client.GetSelfMovement()->GetDestination() && client.GetPendingMoveCount()==1);
	CHECK(!client.StartSelfMove(20,5,false) && !client.RequestSkill(1,55,0,0));
	pump([&]{return client.responses==5;});
	// 거절 응답이면 서버도 잠그지 않았으므로 잠금이 풀린다. 잠금은 승인 응답부터 센다.
	CHECK(client.m_skillState.GetRemainingCooldownMs(1)==800 && !client.m_skillState.IsMoveLocked());
	client.StepSkills(1);
	CHECK(client.StartSelfMove(80,0,false));
	pump([&]{return client.responses==6;});
	CHECK(client.GetSelfMovement()->GetDestination() && client.GetSelfMovement()->GetPosition().m_xCm==0 && client.origins==0);
	CHECK(client.RequestSkill(7,55,-99,-99));
	CHECK(!client.RequestSkill(1,55,0,0) && client.starts==2 && client.fires==1);
	pump([&]{return client.responses==9;});
	CHECK(client.origins==1 && client.GetSelfMovement()->GetPosition().m_xCm==12);
	client.StepSkills(0.25);
	CHECK(client.StartSelfMove(90,14,false));
	client.StepSelfMovement(0.1);
	CHECK(client.GetSelfMovement()->GetPosition().m_xCm>12 && client.fires==1);
	client.StepSkills(0.25); client.StepSkills(0.25);
	CHECK(client.fires==2 && client.origin.m_xCm==12 && client.origin.m_yCm==14 && client.aim.m_xCm==290 && client.aim.m_yCm==0);
	pump([&]{return client.responses==10;});
	CHECK(client.origins==1 && client.GetSelfMovement()->GetDestination());
	CHECK(client.hits==2 && client.skills==1 && client.casts==1 && client.missingHits==1 && client.missingCasters==2);
	// 56은 맞아서 70이 됐다가(onObservedSkillHit에서 확인) NotiHpChange로 100이 됐다. 회복은 피해로 알리지 않는다.
	CHECK(client.missingHpChanges==1);
	CHECK(client.GetObservedObjects().at(55).m_hp==0 && client.GetObservedObjects().at(56).m_hp==100);
	pump([&]{return client.GetObservedObjects().contains(90);});
	// 내가 맞아 97이 됐다가(onObservedSkillHit에서 확인) NotiHpChange로 99가 됐다. 나는 모르는 대상으로 세지 않는다.
	CHECK(client.selfHits==1 && client.GetSelfHp()==99 && client.GetSelfMaxHp()==100);
	CHECK(client.missingHits==1 && client.missingHpChanges==1);
	// 시전한 56은 시전 좌표에 그대로 서 있고, 이동 잠금이 없는 스킬을 쓴 57은 계속 걷는다.
	CHECK(client.walkingCasts==2 && client.GetObservedNextPoint(57));
	CHECK(client.GetObservedObjects().at(90).m_xCm == 22);
	client.StepNearbyMovement(.25);
	CHECK(client.GetObservedObjects().at(90).m_xCm == 322);
	CHECK(client.GetObservedObjects().at(56).m_xCm == 291 && client.GetObservedObjects().at(56).m_yCm == 30);
	CHECK(client.GetObservedObjects().at(57).m_yCm == 25);
	client.StepNearbyMovement(.5);
	CHECK(client.GetObservedObjects().at(90).m_xCm == 622 && !client.GetObservedNextPoint(90));
	CHECK(!client.RequestSkill(2, 55, 22, 14) && !client.RequestSkill(3, 55, 22, 14));
	CHECK(client.RequestSkill(2, 55, 22, 700));
	CHECK(client.starts==3 && client.fires==3 && client.aim.m_yCm==700 && client.m_skillState.IsMoveLockedBy(3));
	client.StepSkills(.4);
	CHECK(client.RequestSkill(3, 55, 22, 700));
	CHECK(client.starts==4 && client.fires==3 && client.origin.m_xCm==22 && client.origin.m_yCm==14);
	CHECK(client.aim.m_xCm==22 && client.aim.m_yCm==700 && client.m_skillState.IsMoveLockedBy(4));
	client.StepSkills(.6);
	CHECK(client.fires==4 && client.aim.m_xCm==22 && client.aim.m_yCm==700 && client.GetObservedObjects().at(80).m_hp==100);
	client.StepSkills(3);
	CHECK(client.RequestSkill(2, 55, 22, -700));
	CHECK(client.fires==5 && client.aim.m_yCm==-700);
	// 잠금은 승인 응답부터 센다. 응답(요청 3~5)을 받은 뒤 잠금 시간이 지나야 이동할 수 있다.
	pump([&](){ return client.responses == 13; });
	client.StepSkills(1);
	CHECK(client.StartSelfMove(90, 14, false));
	const auto pendingMoves = client.GetPendingMoveCount();
	CHECK(!client.RequestSkill(4, 80, 823, 14));
	CHECK(!client.RequestSkill(9, 80, 22, 14));
	CHECK(client.GetSkillCooldown(9, remaining, total) && remaining == 0 && total > 0);
	CHECK(client.RequestSkill(5, 80, 22, 14));
	CHECK(!client.RequestSkill(5, 80, 22, 14));
	CHECK(client.starts == 6 && client.fires == 6 && client.aim.m_xCm == 22 && client.aim.m_yCm == 14);
	pump([&](){ return client.responses == 14; });
	double castFraction{};
	CHECK(!client.GetSelfCastProgress(castFraction) && !client.m_skillState.IsMoveLocked());
	CHECK(client.GetSelfMovement()->GetPosition().m_xCm == 22 && client.GetSelfMovement()->GetDestination());
	CHECK(client.GetSelfMovement()->GetDestination()->m_xCm == 90 && client.GetPendingMoveCount() == pendingMoves);
	client.StepSelfMovement(.1);
	CHECK(client.GetSelfMovement()->GetPosition().m_xCm == 32 && client.GetObservedObjects().at(80).m_hp == 100 && client.hits == 2);
	CHECK(!client.RequestSkill(6, 80, 32, 14));
	CHECK(client.RequestSkill(6, 80, -400, 210));
	CHECK(!client.GetSelfCastProgress(castFraction) && client.IsMoveLocked());
	pump([&](){ return client.responses == 15; });
	CHECK(client.GetSelfCastProgress(castFraction));
	CHECK(client.GetSkillCooldown(6, remaining, total) && remaining == 2 && total == 2);
	CHECK(!client.RequestSkill(6, 80, -400, 210));
	client.StepSkills(.4);
	CHECK(client.starts == 7 && client.fires == 7 && client.aim.m_xCm == -400 && client.aim.m_yCm == 210);
	CHECK(!client.GetObservedObjects().contains(91) && client.GetObservedObjects().at(80).m_hp == 100);
	CHECK(!client.RequestSkill(4, 80, 832, 15));
	CHECK(client.RequestSkill(4, 80, 832, 14));
	CHECK(!client.RequestSkill(4, 80, 832, 14));
	client.StepSkills(6);
	CHECK(client.GetObservedObjects().contains(89) && client.GetObservedObjects().at(80).m_hp == 100);
	CHECK(client.RequestWorldMove(9));
	CHECK(!client.RequestSkill(1,55,0,0));
	pump([&]{return !client.GetWorldEntry().IsMovePending();});
	CHECK(!client.GetObservedObjects().contains(55) && !client.GetObservedObjects().contains(90));
	CHECK(client.GetObservedObjects().at(80).m_hp == 75 && client.hits == 3);
	CHECK(client.GetObservedObjects().at(91).m_casterId == 57 && client.GetObservedObjects().at(91).m_xCm == -120);
	// 시전하면서 걷다가 죽는다. 걷던 자리에 서고, 남은 이동 요청의 거절이 와도 그대로다.
	client.StepSkills(4);
	CHECK(client.RequestSkill(4, 0, 32, 14) && client.StartSelfMove(90, 14, false) && client.StartSelfMove(60, 14, false));
	client.StepSelfMovement(.1);
	CHECK(client.GetPendingMoveCount() > 1 && !client.IsSelfDead());
	pump([&]()
		{
			return client.GetPendingMoveCount() == 0;
		});
	CHECK(client.deaths == 1 && client.selfHits == 3);
	client.StepSelfMovement(1);
	CHECK(client.GetSelfMovement()->GetPosition().m_xCm == 42 && client.GetSelfMovement()->GetPosition().m_yCm == 14);
	// 시전하던 스킬은 나가지 않고 쿨타임은 남는다.
	client.StepSkills(2);
	CHECK(client.starts == 9 && client.fires == 8 && client.m_skillState.GetRemainingCooldownMs(4) == 8000);
	// 취소된 시전은 나가지 않으므로, 다음 스킬부터 다시 시작한 수와 나간 수를 맞춰 센다.
	client.fires = client.starts;
	// 죽은 동안에는 아무것도 보내지 않는다. 상대가 추가로 온 데이터가 없는지 본다.
	CHECK(!client.StartSelfMove(90, 14, false) && !client.StopSelfMove());
	CHECK(!client.RequestSkill(5, 0, 42, 14) && !client.RequestWorldMove(9));
	// 마을 부활은 부활 대기 시간이 지나야 요청한다. 아이템을 쓰면 기다리지 않는다. 응답 전에는 다시 보내지 않는다.
	CHECK(!client.RequestRevive(false) && client.RequestRevive(true) && !client.RequestRevive(true) && client.IsSelfDead());
	pump([&]()
		{
			return client.revives == 1;
		});
	// 맵을 옮기지 않고 서버가 알려 준 자리에서 살아난다. 보이는 객체는 그대로고, 다시 걷고 스킬을 쓴다. 살아 있으면 부활을 요청하지 않는다.
	CHECK(client.GetSelfHp() == 100 && client.GetWorldEntry().GetState() == State::Completed && client.GetObservedObjects().contains(80));
	const GameCoreLib::Geometry::SCoord2D revivedAt{60, 20};
	CHECK(client.GetSelfMovement()->GetPosition() == revivedAt && !client.RequestRevive(true));
	CHECK(client.StartSelfMove(90, 14, false) && client.RequestSkill(5, 0, 60, 20));
	// 다시 죽는다. 자동 부활 시간이 되면 마을 부활을 요청한다.
	pump([&]()
		{
			client.StepRevive();
			return client.reviveRejections == 1;
		});
	// 거절되면 여전히 죽어 있고, 부활 대기 시간을 처음부터 다시 잰다.
	CHECK(client.deaths == 2 && client.IsSelfDead() && !client.RequestRevive(false));
	pump([&]()
		{
			return client.RequestRevive(false);
		});
	pump([&]()
		{
			return client.revives == 2;
		});
	// 다른 맵이면 맵 이동을 승인받았을 때와 같이 이전 맵을 비우고 로딩부터 한다.
	CHECK(client.GetWorldEntry().GetState() == State::Loading && client.GetWorldEntry().GetMapId() == 1);
	CHECK(client.GetWorldEntry().GetInstanceId() == 222 && client.GetObservedObjects().empty() && !client.GetSelfMovement());
	CHECK(client.ConfigureWorldMovement(100, *GameData::Client::World::CMapTable::FindNavMesh(1)));
	CHECK(client.RequestWorldMoveCompletion());
	wait(State::Completed);
	CHECK(client.GetSelfHp() == 90 && !client.IsSelfDead() && client.GetSelfMovement()->GetPosition().m_xCm == 5);
	// 마을에서 걷다가 또 죽어 부활을 요청하고, 응답을 받기 전에 끊는다.
	CHECK(client.StartSelfMove(90, 14, false));
	pump([&]()
		{
			return client.deaths == 3;
		});
	CHECK(client.RequestRevive(true));
	client.Disconnect();
	CHECK(!client.RequestSkill(1,56,0,0) && client.starts==10 && client.m_skillState.GetRemainingCooldownMs(1)==0);
	pump([&]{return !client.IsActive();});
	CHECK(client.GetObservedObjects().empty() && !client.GetObservedNextPoint(91) && !client.IsSelfDead());
	// 다시 접속해서 죽으면 부활을 요청할 수 있다. 앞의 접속에서 받지 못한 응답을 기다리지 않는다.
	CHECK(client.Connect("127.0.0.1", port, 0x77, 5000));
	wait(State::Loading);
	CHECK(client.ConfigureWorldMovement(100, *GameData::Client::World::CMapTable::FindNavMesh(1)));
	CHECK(client.RequestWorldMoveCompletion());
	pump([&]()
		{
			return client.deaths == 4;
		});
	CHECK(client.RequestRevive(true));
	client.Disconnect();
	pump([&]()
		{
			return !client.IsActive();
		});
	network.Stop();
}
