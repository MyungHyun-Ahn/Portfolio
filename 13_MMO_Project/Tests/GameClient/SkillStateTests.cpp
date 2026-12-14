#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <limits>
#include <optional>
#include <unordered_map>
#include <vector>
#include "GameData/IGameDataTable.h"
#include "GameData/CGameDataReader.h"
#include "Common/GameDataEnums.h"
#include "Client/Skill/Skill.h"
#include "Client/Skill/Skill.TableBase.g.h"
#include "CSkillState.h"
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


#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "SkillStateTests:%d: %s\n", __LINE__, #x); std::exit(EXIT_FAILURE); } } while (false)

namespace
{
	class CSkillRows final : public GameData::Client::Skill::CSkillTableBase
	{
	public:
		using CSkillTableBase::GetRows;
		bool Init() override { return true; }
		bool Validate() const override { return true; }
	};
}

int main(int argc, char** argv)
{
	CSkillRows table;
	CHECK(argc == 2 && table.Load(argv[1]));
	const auto& slash = table.GetRows().at(1);
	const auto& cone = table.GetRows().at(2);
	Game::CSkillState a, b;
	CHECK(a.CanUse(1) && a.GetCooldown(1) == 0);
	CHECK(a.Use(slash, 11, {}, {}) && !a.Use(slash, 12, {}, {}));
	a.Step(0.125);
	CHECK(a.CanUse(2) && a.Use(cone, 12, {}, {}));
	CHECK(a.GetCooldown(1) == 675 && a.GetCooldown(2) == 3000);
	CHECK(b.Use(slash, 11, {}, {}));
	a.Step(0.675);
	CHECK(a.CanUse(1) && !a.CanUse(2) && a.GetCooldown(2) == 2325);
	CHECK(b.GetCooldown(1) == 800 && b.CanUse(2));
	a.Step(60);
	CHECK(a.CanUse(2) && a.GetCooldown(2) == 0);
	const auto& thrust = table.GetRows().at(3);
	Game::CSkillState faulted;
	failNextAllocation = true;
	try { CHECK(!faulted.Use(thrust, 30, {}, {})); }
	catch (const std::bad_alloc&) { CHECK(false && "cooldown allocation escaped Use"); }
	CHECK(!failNextAllocation && faulted.CanUse(3) && !faulted.IsMoveLocked() && !faulted.Step(6));
	CHECK(faulted.Use(slash, 29, {}, {}));
	int sends{};
	CHECK(!faulted.UseIfSent(thrust, 30, {}, {}, [&]() noexcept { ++sends; return false; }));
	CHECK(sends == 1 && faulted.CanUse(3) && faulted.IsMoveLockedBy(29) && faulted.GetCooldown(1) == 800);
	CHECK(faulted.UseIfSent(thrust, 30, {}, {}, [&]() noexcept { ++sends; failNextAllocation = true; return true; }));
	CHECK(failNextAllocation && sends == 2 && faulted.IsMoveLockedBy(30));
	failNextAllocation = false;
	GameCoreLib::Math::SCoord2D origin{-8, 12}, aim{39, -52};
	CHECK(a.Use(thrust, 31, origin, aim));
	double progress{};
	CHECK(!a.GetSelfCastProgress(progress));
	a.SetCastAccepted(31, 1, true);
	CHECK(!a.GetSelfCastProgress(progress));
	a.SetCastAccepted(31, 3, true);
	CHECK(a.GetSelfCastProgress(progress) && progress == 0 && !b.GetSelfCastProgress(progress));
	origin = aim = {};
	CHECK(!a.CanUse(1) && !a.Use(slash, 32, {}, {}));
	CHECK(!a.Step(0.599) && !a.Step(0));
	CHECK(a.GetSelfCastProgress(progress) && std::abs(progress - 599.0 / thrust.GetCastTimeMs()) < 1e-6);
	auto cast = a.Step(0.001);
	CHECK(!a.GetSelfCastProgress(progress));
	CHECK(cast && cast->m_skillId == 3 && cast->m_requestId == 31);
	CHECK(cast->m_origin.m_xCm == -8 && cast->m_origin.m_yCm == 12);
	CHECK(cast->m_aim.m_xCm == 39 && cast->m_aim.m_yCm == -52);
	CHECK(a.CanUse(1) && !a.Step(10));
	CHECK(a.Use(slash, 41, {}, {}));
	CHECK(a.IsMoveLocked() && a.IsMoveLockedBy(41));
	CHECK(!a.SetCastOrigin(41, origin) && !a.Step(0.001));
	CHECK(a.Use(thrust, 42, {-3, 5}, {-7, 9}));
	CHECK(!a.IsMoveLockedBy(41) && a.IsMoveLockedBy(42));
	CHECK(!a.SetCastOrigin(41, {}) && a.SetCastOrigin(42, {73, -61}));
	CHECK(!a.SetCastOrigin(41, {}) && !a.Step(0.599));
	CHECK(a.IsMoveLockedBy(42));
	cast = a.Step(0.001);
	CHECK(cast && cast->m_origin.m_xCm == 73 && cast->m_origin.m_yCm == -61);
	CHECK(cast->m_aim.m_xCm == -7 && cast->m_aim.m_yCm == 9);
	CHECK(!a.IsMoveLocked() && !a.IsMoveLockedBy(42) && !a.SetCastOrigin(42, {}));
	CHECK(a.Use(cone, 43, {}, {}) && a.IsMoveLockedBy(43));
	CHECK(!a.Step(0.400) && !a.IsMoveLockedBy(43));
	a.Step(10);
	CHECK(a.Use(thrust, 51, {}, {}));
	CHECK(!a.Step(0.250) && a.IsMoveLockedBy(51));
	a.SetCastAccepted(51, 3, true);
	CHECK(a.GetSelfCastProgress(progress));
	a.SetCastAccepted(50, 3, false);
	CHECK(a.GetSelfCastProgress(progress));
	a.SetCastAccepted(51, 3, false);
	CHECK(!a.GetSelfCastProgress(progress) && a.IsMoveLockedBy(51));
	a.SetCastAccepted(51, 3, true);
	a.Clear();
	CHECK(!a.GetSelfCastProgress(progress));
	CHECK(a.CanUse(1) && !a.CanUse(3) && a.GetCooldown(3) == 4750);
	CHECK(!a.IsMoveLocked() && !a.SetCastOrigin(51, {}) && !a.Step(4.750));
	CHECK(a.CanUse(3));
	for (const unsigned duration : {0u, 249u, 250u, 251u})
	{
		Game::CSkillState locks;
		auto first = slash, next = cone;
		first.m_moveLockMs = 500;
		next.m_moveLockMs = duration;
		CHECK(locks.Use(first, 61, {}, {}));
		locks.Step(0.250);
		CHECK(locks.Use(next, 62, {}, {}));
		const auto owner = duration >= 250 ? 62u : 61u;
		CHECK(locks.IsMoveLockedBy(owner));
		locks.Step(0.249);
		CHECK(locks.IsMoveLockedBy(owner));
		locks.Step(0.001);
		CHECK(locks.IsMoveLocked() == (duration > 250));
	}
	for (const double invalid : {0.0, -1.0, std::numeric_limits<double>::quiet_NaN(),
		std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity()})
	{
		Game::CSkillState timers;
		CHECK(timers.Use(thrust, 71, {}, {}));
		CHECK(!timers.Step(invalid) && timers.GetCooldown(3) == 5000 && timers.IsMoveLockedBy(71));
		CHECK(!timers.Step(0.599) && timers.IsMoveLockedBy(71));
		const auto completed = timers.Step(0.001);
		CHECK(completed && completed->m_requestId == 71 && !timers.IsMoveLocked());
	}
	std::puts("SkillStateTests PASS");
}
