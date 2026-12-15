#include <cstdint>
#include <cstdio>
#include <optional>
#include "Common/GameDataEnums.h"
#include "Server/Skill/Skill.h"
#include "Tables/Common/SkillRowRules.h"

namespace
{
	using GameData::EObjectType;
	using GameData::SkillAreaAnchor;
	using GameData::SkillAreaShape;
	using GameData::SkillTargeting;

	// 서버 쪽 생성 행 타입을 그대로 쓴다. 규칙 함수는 서버와 클라이언트 행에 공통인 조회 함수만 부른다.
	using SRow = GameData::Server::Skill::SSkillRow;

	[[nodiscard]]
	SRow MakeRow(SkillTargeting targeting, std::uint32_t castRangeCm, SkillAreaShape shape, SkillAreaAnchor anchor,
		std::uint32_t maxTargetCount)
	{
		SRow row;
		row.m_targeting = targeting;
		row.m_castRangeCm = castRangeCm;
		row.m_areaShape = shape;
		row.m_areaAnchor = anchor;
		row.m_maxTargetCount = maxTargetCount;
		return row;
	}

	// Skill 표의 처음 여섯 행과 같은 조합이다.
	[[nodiscard]]
	SRow Slash()
	{
		return MakeRow(SkillTargeting::Target, 250, SkillAreaShape::None, SkillAreaAnchor::Caster, 1);
	}

	[[nodiscard]]
	SRow Sweep()
	{
		SRow row = MakeRow(SkillTargeting::AutoTarget, 0, SkillAreaShape::Cone, SkillAreaAnchor::Caster, 8);
		row.m_areaRadiusCm = 350;
		row.m_areaAngleDeg = 120;
		return row;
	}

	[[nodiscard]]
	SRow Pierce()
	{
		SRow row = MakeRow(SkillTargeting::AutoTarget, 0, SkillAreaShape::Rectangle, SkillAreaAnchor::Caster, 8);
		row.m_areaWidthCm = 150;
		row.m_areaLengthCm = 600;
		return row;
	}

	[[nodiscard]]
	SRow Pillar()
	{
		SRow row = MakeRow(SkillTargeting::NonTarget, 800, SkillAreaShape::Circle, SkillAreaAnchor::Point, 16);
		row.m_areaRadiusCm = 250;
		row.m_skillObjectType = EObjectType::AreaEffect;
		row.m_durationMs = 5000;
		row.m_tickIntervalMs = 1000;
		return row;
	}

	[[nodiscard]]
	SRow Whirl()
	{
		SRow row = MakeRow(SkillTargeting::NonTarget, 0, SkillAreaShape::Circle, SkillAreaAnchor::Caster, 16);
		row.m_areaRadiusCm = 300;
		return row;
	}

	[[nodiscard]]
	SRow Fireball()
	{
		SRow row = MakeRow(SkillTargeting::NonTarget, 0, SkillAreaShape::None, SkillAreaAnchor::Caster, 1);
		row.m_skillObjectType = EObjectType::Projectile;
		row.m_projectileSpeedCmPerSec = 1200;
		row.m_projectileRadiusCm = 60;
		row.m_projectileRangeCm = 1500;
		return row;
	}

	int g_failures = 0;

	void Expect(bool expected, const SRow &row, const char *pName)
	{
		if (GameData::IsValidSkillRow(row) != expected)
		{
			std::printf("FAIL: %s should be %s\n", pName, expected ? "valid" : "invalid");
			++g_failures;
		}
	}

	// 맞는 행에서 값 하나만 바꿔 거절되는지 본다.
	template<typename TChange>
	void Reject(SRow row, TChange change, const char *pName)
	{
		change(row);
		Expect(false, row, pName);
	}
}

int main(void)
{
	Expect(true, Slash(), "slash");
	Expect(true, Sweep(), "sweep");
	Expect(true, Pierce(), "pierce");
	Expect(true, Pillar(), "pillar");
	Expect(true, Whirl(), "whirl");
	Expect(true, Fireball(), "fireball");

	// 경계값은 받는다.
	SRow row = Sweep();
	row.m_areaAngleDeg = 360;
	row.m_maxTargetCount = 32;
	Expect(true, row, "cone 360 degrees and 32 targets");
	row = Pillar();
	row.m_tickIntervalMs = row.m_durationMs;
	Expect(true, row, "tick equal to duration");
	// 조준점에 놓는 즉발 원(메테오)과 관통하는 투사체도 맞는 조합이다.
	row = Pillar();
	row.m_skillObjectType.reset();
	row.m_durationMs = 0;
	row.m_tickIntervalMs = 0;
	Expect(true, row, "instant circle at the aim point");
	row.m_targeting = SkillTargeting::AutoTarget;
	Expect(true, row, "auto target circle at the aim point");
	row = Fireball();
	row.m_maxTargetCount = 3;
	Expect(true, row, "piercing projectile");

	// 대상 수
	Reject(Slash(), [](SRow &r) { r.m_maxTargetCount = 0; }, "zero targets");
	Reject(Sweep(), [](SRow &r) { r.m_maxTargetCount = 33; }, "33 targets");
	Reject(Slash(), [](SRow &r) { r.m_maxTargetCount = 2; }, "target skill with two targets");

	// Target: 사거리만 쓴다.
	Reject(Slash(), [](SRow &r) { r.m_castRangeCm = 0; }, "target without range");
	Reject(Slash(), [](SRow &r) { r.m_areaShape = SkillAreaShape::Circle; r.m_areaRadiusCm = 100; }, "target with a shape");
	Reject(Slash(), [](SRow &r) { r.m_durationMs = 1000; r.m_tickIntervalMs = 500; }, "target with duration");
	Reject(Slash(), [](SRow &r) { r.m_areaAnchor = SkillAreaAnchor::Point; }, "target with a point anchor");

	// 모양과 치수
	Reject(Sweep(), [](SRow &r) { r.m_areaShape = SkillAreaShape::None; r.m_areaRadiusCm = 0; r.m_areaAngleDeg = 0; },
		"auto target without shape");
	Reject(Sweep(), [](SRow &r) { r.m_areaRadiusCm = 0; }, "cone without radius");
	Reject(Sweep(), [](SRow &r) { r.m_areaAngleDeg = 0; }, "cone without angle");
	Reject(Sweep(), [](SRow &r) { r.m_areaAngleDeg = 361; }, "cone over 360 degrees");
	Reject(Sweep(), [](SRow &r) { r.m_areaWidthCm = 100; }, "cone with a width");
	Reject(Sweep(), [](SRow &r) { r.m_areaAnchor = SkillAreaAnchor::Point; r.m_castRangeCm = 500; }, "cone at the aim point");
	Reject(Pierce(), [](SRow &r) { r.m_areaWidthCm = 0; }, "rectangle without width");
	Reject(Pierce(), [](SRow &r) { r.m_areaLengthCm = 0; }, "rectangle without length");
	Reject(Pierce(), [](SRow &r) { r.m_areaRadiusCm = 100; }, "rectangle with a radius");
	Reject(Pierce(), [](SRow &r) { r.m_areaAnchor = SkillAreaAnchor::Point; r.m_castRangeCm = 500; }, "rectangle at the aim point");
	Reject(Whirl(), [](SRow &r) { r.m_areaRadiusCm = 0; }, "circle without radius");
	Reject(Whirl(), [](SRow &r) { r.m_areaAngleDeg = 90; }, "circle with an angle");

	// 사거리는 조준점에 놓는 범위에서만 쓴다.
	Reject(Whirl(), [](SRow &r) { r.m_castRangeCm = 500; }, "caster circle with range");
	Reject(Pillar(), [](SRow &r) { r.m_castRangeCm = 0; }, "point circle without range");

	// 지속
	Reject(Pillar(), [](SRow &r) { r.m_tickIntervalMs = 0; }, "duration without tick");
	Reject(Whirl(), [](SRow &r) { r.m_tickIntervalMs = 500; }, "tick without duration");
	Reject(Pillar(), [](SRow &r) { r.m_tickIntervalMs = r.m_durationMs + 1; }, "tick longer than duration");
	Reject(Sweep(), [](SRow &r) { r.m_durationMs = 1000; r.m_tickIntervalMs = 500; }, "auto target with duration");
	Reject(Sweep(), [](SRow &r) { r.m_skillObjectType = EObjectType::AreaEffect; r.m_durationMs = 1000; r.m_tickIntervalMs = 500; },
		"auto target area effect");

	// 객체 종류(SkillObjectType)와 그 객체의 열은 함께 있어야 한다.
	Reject(Pillar(), [](SRow &r) { r.m_skillObjectType.reset(); }, "duration without the area effect type");
	Reject(Whirl(), [](SRow &r) { r.m_skillObjectType = EObjectType::AreaEffect; }, "area effect type without duration");
	Reject(Fireball(), [](SRow &r) { r.m_skillObjectType.reset(); }, "projectile columns without the projectile type");
	Reject(Whirl(), [](SRow &r) { r.m_skillObjectType = EObjectType::Projectile; }, "projectile type without projectile columns");
	Reject(Pillar(), [](SRow &r) { r.m_skillObjectType = EObjectType::Projectile; }, "area effect columns with the projectile type");

	// 투사체
	Reject(Fireball(), [](SRow &r) { r.m_projectileRadiusCm = 0; }, "projectile without radius");
	Reject(Fireball(), [](SRow &r) { r.m_projectileRangeCm = 0; }, "projectile without range");
	Reject(Fireball(), [](SRow &r) { r.m_projectileSpeedCmPerSec = 0; }, "projectile without speed");
	Reject(Fireball(), [](SRow &r) { r.m_areaShape = SkillAreaShape::Circle; r.m_areaRadiusCm = 100; }, "projectile with a shape");
	Reject(Fireball(), [](SRow &r) { r.m_durationMs = 1000; r.m_tickIntervalMs = 500; }, "projectile with duration");
	Reject(Fireball(), [](SRow &r) { r.m_castRangeCm = 500; }, "projectile with cast range");
	Reject(Fireball(), [](SRow &r) { r.m_targeting = SkillTargeting::AutoTarget; }, "auto target projectile");
	Reject(Whirl(), [](SRow &r) { r.m_areaShape = SkillAreaShape::None; r.m_areaRadiusCm = 0; }, "non target without shape or projectile");

	// 표에 없는 값
	Reject(Slash(), [](SRow &r) { r.m_targeting = static_cast<SkillTargeting>(0); }, "unknown targeting");

	if (g_failures == 0)
	{
		std::printf("PASS: skill row rules\n");
	}
	return g_failures == 0 ? 0 : 1;
}
