#include "GameCoreLibPch.h"
#include <cstdio>
#include "Common/GameDataEnums.h"
#include "Server/Skill/Skill.h"
#include "Tables/Common/SkillHitArea.h"

namespace
{
	using GameCoreLib::Geometry::SCoord2D;
	using GameData::SkillAreaAnchor;
	using GameData::SkillAreaShape;

	int g_failures = 0;

	void Expect(bool expected, bool actual, const char *pName)
	{
		if (expected != actual)
		{
			std::printf("FAIL: %s should be %s\n", pName, expected ? "hit" : "miss");
			++g_failures;
		}
	}

	// 범위를 만들어 대상 하나를 판정한다.
	[[nodiscard]]
	bool InCone(SCoord2D apex, SCoord2D direction, double radiusCm, double angleDeg, SCoord2D target, double targetRadiusCm)
	{
		return GameCoreLib::Geometry::OverlapsCircle(GameCoreLib::Geometry::MakeCone(apex, direction, radiusCm, angleDeg), target,
			targetRadiusCm);
	}

	[[nodiscard]]
	bool InRectangle(SCoord2D start, SCoord2D direction, double widthCm, double lengthCm, SCoord2D target, double targetRadiusCm)
	{
		return GameCoreLib::Geometry::OverlapsCircle(GameCoreLib::Geometry::MakeRectangle(start, direction, widthCm, lengthCm), target,
			targetRadiusCm);
	}

	[[nodiscard]]
	bool InCapsule(SCoord2D start, SCoord2D end, double radiusCm, SCoord2D target, double targetRadiusCm)
	{
		return GameCoreLib::Geometry::OverlapsCircle(GameCoreLib::Geometry::MakeCapsule(start, end, radiusCm), target, targetRadiusCm);
	}

	constexpr SCoord2D kOrigin{0.0, 0.0};
	constexpr SCoord2D kEast{1.0, 0.0};
	constexpr SCoord2D kNorth{0.0, 1.0};

	void CheckDirection()
	{
		const auto east = GameCoreLib::Geometry::FindDirection({100.0, 50.0}, {400.0, 50.0});
		Expect(true, east.has_value() && east->m_xCm == 1.0 && east->m_yCm == 0.0, "direction east");
		const auto diagonal = GameCoreLib::Geometry::FindDirection(kOrigin, {-300.0, -400.0});
		Expect(true, diagonal.has_value() && std::abs(diagonal->m_xCm + 0.6) < 1e-12 && std::abs(diagonal->m_yCm + 0.8) < 1e-12,
			"direction has length one");
		Expect(false, GameCoreLib::Geometry::FindDirection({7.0, -3.0}, {7.0, -3.0}).has_value(), "no direction between equal points");
	}

	void CheckLerp()
	{
		// 계산 오차가 나는 좌표에서도 양 끝은 정확히 그 점이다.
		constexpr SCoord2D from{24.3, -225.6};
		constexpr SCoord2D to{-9.0, 100.0};
		Expect(true, GameCoreLib::Geometry::Lerp(from, to, 0.0) == from, "lerp starts exactly at from");
		Expect(true, GameCoreLib::Geometry::Lerp(from, to, 1.0) == to, "lerp ends exactly at to");
		Expect(true, GameCoreLib::Geometry::Lerp({0.0, 100.0}, {200.0, -100.0}, 0.25) == SCoord2D{50.0, 50.0}, "lerp quarter");
	}

	void CheckCircle()
	{
		// 반지름 300, 대상 반지름 40이면 중심 거리 340까지 맞는다.
		Expect(true, GameCoreLib::Geometry::IsInCircle(kOrigin, 300.0, {0.0, 0.0}, 40.0), "circle center");
		Expect(true, GameCoreLib::Geometry::IsInCircle(kOrigin, 300.0, {340.0, 0.0}, 40.0), "circle touching");
		Expect(false, GameCoreLib::Geometry::IsInCircle(kOrigin, 300.0, {340.5, 0.0}, 40.0), "circle just outside");
		Expect(false, GameCoreLib::Geometry::IsInCircle(kOrigin, 300.0, {320.0, 0.0}, 0.0), "circle point target outside");
		Expect(true, GameCoreLib::Geometry::IsInCircle(kOrigin, 300.0, {320.0, 0.0}, 20.0), "circle body radius reaches in");
		Expect(true, GameCoreLib::Geometry::IsInCircle({1000.0, -500.0}, 300.0, {1000.0 - 180.0, -500.0 + 240.0}, 0.0),
			"circle away from origin");
		// 사거리 검사(Target)도 같은 함수다.
		Expect(true, GameCoreLib::Geometry::IsInCircle(kOrigin, 250.0, {0.0, -290.0}, 40.0), "cast range touching");
		Expect(false, GameCoreLib::Geometry::IsInCircle(kOrigin, 250.0, {0.0, -291.0}, 40.0), "cast range outside");
	}

	void CheckCone()
	{
		// 동쪽을 보는 반지름 350, 전체 120도(좌우 60도) 부채꼴.
		const auto hit = [](SCoord2D target, double radius)
		{
			return InCone(kOrigin, kEast, 350.0, 120.0, target, radius);
		};
		Expect(true, hit({200.0, 0.0}, 0.0), "cone on the axis");
		Expect(true, hit({350.0, 0.0}, 0.0), "cone at the arc");
		Expect(false, hit({351.0, 0.0}, 0.0), "cone past the arc");
		Expect(true, hit({390.0, 0.0}, 40.0), "cone body reaches the arc");
		Expect(false, hit({391.0, 0.0}, 40.0), "cone body short of the arc");
		// 60도 방향(cos 0.5, sin 0.866)의 바로 안과 바로 밖.
		Expect(true, hit({100.0, 170.0}, 0.0), "cone inside the edge");
		Expect(false, hit({100.0, 176.0}, 0.0), "cone outside the edge");
		// 각도 밖이라도 몸이 옆변에 걸치면 맞는다. (100, 176)은 옆변에서 약 1.4 떨어져 있다.
		Expect(true, hit({100.0, 176.0}, 2.0), "cone body touches the edge");
		Expect(false, hit({100.0, 176.0}, 1.0), "cone body short of the edge");
		// 반대쪽 옆변도 같다.
		Expect(true, hit({100.0, -170.0}, 0.0), "cone inside the other edge");
		Expect(false, hit({100.0, -176.0}, 0.0), "cone outside the other edge");
		Expect(true, hit({100.0, -176.0}, 2.0), "cone body touches the other edge");
		Expect(false, hit({100.0, -176.0}, 1.0), "cone body short of the other edge");
		// 꼭짓점 뒤쪽은 몸이 꼭짓점을 덮을 때만 맞는다.
		Expect(false, hit({-50.0, 0.0}, 40.0), "cone behind the apex");
		Expect(true, hit({-40.0, 0.0}, 40.0), "cone body covers the apex");
		// 꼭짓점 뒤에서는 옆변을 뒤로 늘인 직선이 아니라 꼭짓점과의 거리로 본다. (-45, 0)은 그 직선에서 39, 꼭짓점에서 45 떨어져 있다.
		Expect(false, hit({-45.0, 0.0}, 40.0), "cone behind the apex is measured from the apex");
		Expect(true, hit({0.0, 0.0}, 0.0), "cone apex itself");
		// 옆변의 끝(호의 모서리) 바깥.
		Expect(true, hit({175.0 + 10.0, 303.1 + 17.3}, 21.0), "cone body touches the arc corner");
		Expect(false, hit({175.0 + 10.0, 303.1 + 17.3}, 19.0), "cone body short of the arc corner");
		// 옆변의 끝을 지나 바깥으로 비켜난 대상은 옆변을 늘인 직선이 아니라 끝점과의 거리로 본다.
		// (164.0, 344.1)은 그 직선에서 30, 끝점에서 약 42.4 떨어져 있고 꼭짓점에서는 381이라 원 검사는 통과한다.
		Expect(false, hit({164.0, 344.1}, 40.0), "cone past the edge end is measured from the end");
		Expect(true, hit({164.0, 344.1}, 43.0), "cone body touches the edge end");
		// 방향을 바꾸면 범위도 돈다.
		Expect(true, InCone(kOrigin, kNorth, 350.0, 120.0, {0.0, 200.0}, 0.0), "cone facing north");
		Expect(false, InCone(kOrigin, kNorth, 350.0, 120.0, {200.0, 0.0}, 0.0), "cone facing north misses the east");
		// 180도보다 넓은 부채꼴과 360도.
		Expect(true, InCone(kOrigin, kEast, 350.0, 270.0, {-100.0, 150.0}, 0.0), "wide cone covers behind the side");
		Expect(false, InCone(kOrigin, kEast, 350.0, 270.0, {-200.0, 0.0}, 0.0), "wide cone leaves the back open");
		// 옆변이 격자에 딱 맞는 각도에서는 옆변 위의 점과 옆변에 딱 닿은 몸이 맞는다.
		Expect(true, InCone(kOrigin, kEast, 350.0, 180.0, {0.0, 100.0}, 0.0), "half circle on the edge");
		Expect(true, InCone(kOrigin, kEast, 350.0, 180.0, {0.0, -100.0}, 0.0), "half circle on the other edge");
		Expect(true, InCone(kOrigin, kEast, 350.0, 180.0, {-40.0, 100.0}, 40.0), "half circle body touches the edge");
		Expect(false, InCone(kOrigin, kEast, 350.0, 180.0, {-41.0, 100.0}, 40.0), "half circle body short of the edge");
		Expect(false, InCone(kOrigin, kEast, 350.0, 180.0, {-1.0, 100.0}, 0.0), "half circle behind the edge");
		Expect(true, InCone(kOrigin, kEast, 350.0, 90.0, {100.0, 100.0}, 0.0), "quarter cone on the edge");
		Expect(true, InCone(kOrigin, kEast, 350.0, 90.0, {100.0, -100.0}, 0.0), "quarter cone on the other edge");
		Expect(false, InCone(kOrigin, kEast, 350.0, 90.0, {100.0, 101.0}, 0.0), "quarter cone outside the edge");
		Expect(true, InCone(kOrigin, kEast, 350.0, 270.0, {-100.0, 100.0}, 0.0), "wide cone on the edge");
		Expect(true, InCone(kOrigin, kEast, 350.0, 270.0, {-100.0, -100.0}, 0.0), "wide cone on the other edge");
		Expect(false, InCone(kOrigin, kEast, 350.0, 270.0, {-100.0, 99.0}, 0.0), "wide cone outside the edge");
		Expect(true, InCone(kOrigin, kEast, 350.0, 360.0, {-200.0, 0.0}, 0.0), "full cone is a circle");
		Expect(false, InCone(kOrigin, kEast, 350.0, 360.0, {-351.0, 0.0}, 0.0), "full cone keeps its radius");
	}

	void CheckRectangle()
	{
		// 동쪽으로 뻗는 폭 150(좌우 75), 길이 600 직사각형.
		const auto hit = [](SCoord2D target, double radius)
		{
			return InRectangle(kOrigin, kEast, 150.0, 600.0, target, radius);
		};
		Expect(true, hit({300.0, 0.0}, 0.0), "rectangle middle");
		Expect(true, hit({300.0, 75.0}, 0.0), "rectangle on the side");
		Expect(false, hit({300.0, 76.0}, 0.0), "rectangle outside the side");
		Expect(true, hit({300.0, -115.0}, 40.0), "rectangle body touches the side");
		Expect(false, hit({300.0, -116.0}, 40.0), "rectangle body short of the side");
		Expect(true, hit({600.0, 0.0}, 0.0), "rectangle far end");
		Expect(false, hit({601.0, 0.0}, 0.0), "rectangle past the far end");
		Expect(true, hit({640.0, 0.0}, 40.0), "rectangle body touches the far end");
		Expect(true, hit({0.0, 0.0}, 0.0), "rectangle start");
		Expect(false, hit({-1.0, 0.0}, 0.0), "rectangle behind the start");
		Expect(true, hit({-40.0, 0.0}, 40.0), "rectangle body touches the start");
		// 모서리 (600, 75)에서 (30, 40)만큼 떨어진 대상은 거리 50이다.
		Expect(true, hit({630.0, 115.0}, 50.0), "rectangle body touches the corner");
		Expect(false, hit({630.0, 115.0}, 49.0), "rectangle body short of the corner");
		Expect(true, InRectangle({100.0, 100.0}, kNorth, 150.0, 600.0, {170.0, 650.0}, 0.0), "rectangle facing north");
		Expect(false, InRectangle({100.0, 100.0}, kNorth, 150.0, 600.0, {650.0, 170.0}, 0.0),
			"rectangle facing north misses the east");
	}

	void CheckCapsule()
	{
		// (0, 0)에서 (500, 0)까지, 투사체 반지름 60.
		const auto hit = [](SCoord2D target, double radius)
		{
			return InCapsule(kOrigin, {500.0, 0.0}, 60.0, target, radius);
		};
		Expect(true, hit({250.0, 0.0}, 0.0), "capsule on the line");
		Expect(true, hit({250.0, 100.0}, 40.0), "capsule beside touching");
		Expect(false, hit({250.0, 101.0}, 40.0), "capsule beside outside");
		Expect(true, hit({600.0, 0.0}, 40.0), "capsule past the end touching");
		Expect(false, hit({601.0, 0.0}, 40.0), "capsule past the end outside");
		Expect(true, hit({-100.0, 0.0}, 40.0), "capsule before the start touching");
		Expect(false, hit({-101.0, 0.0}, 40.0), "capsule before the start outside");
		// 기울어진 구간. (0, 0)~(300, 400)에서 옆으로 100 떨어진 점은 (150 + 80, 200 - 60)이다. 방향이 정확한 수가 아니라 경계 양쪽을 본다.
		Expect(true, InCapsule(kOrigin, {300.0, 400.0}, 60.0, {230.0, 140.0}, 40.01), "slanted capsule touching");
		Expect(false, InCapsule(kOrigin, {300.0, 400.0}, 60.0, {230.0, 140.0}, 39.99), "slanted capsule outside");
		// 한 프레임에 대상을 건너뛰어도 지나간 구간으로 맞는다.
		Expect(true, InCapsule({0.0, 0.0}, {1000.0, 0.0}, 10.0, {500.0, 20.0}, 15.0), "fast projectile does not skip");
		// 길이 0인 구간은 원이다.
		Expect(true, InCapsule({10.0, 10.0}, {10.0, 10.0}, 60.0, {110.0, 10.0}, 40.0), "zero capsule touching");
		Expect(false, InCapsule({10.0, 10.0}, {10.0, 10.0}, 60.0, {111.0, 10.0}, 40.0), "zero capsule outside");
	}

	using SRow = GameData::Server::Skill::SSkillRow;

	// 스킬 행으로 범위를 만들어 판정한다. 범위를 만들 수 없으면 맞지 않는다.
	[[nodiscard]]
	bool Hits(const SRow &row, SCoord2D caster, SCoord2D aim, SCoord2D target, double targetRadiusCm)
	{
		const auto area = GameData::MakeSkillHitArea(row, caster, aim);
		return area.has_value() && GameCoreLib::Geometry::OverlapsCircle(*area, target, targetRadiusCm);
	}

	// 스킬이 닿는 거리를 표의 어느 열에서 읽는지 본다.
	void CheckSkillReach()
	{
		SRow target;
		target.m_areaShape = SkillAreaShape::None;
		target.m_castRangeCm = 150;
		Expect(true, GameData::GetSkillReachCm(target) == 150, "target skill reaches its cast range");

		SRow cone;
		cone.m_areaShape = SkillAreaShape::Cone;
		cone.m_areaRadiusCm = 200;
		Expect(true, GameData::GetSkillReachCm(cone) == 200, "cone reaches its radius");

		SRow rectangle;
		rectangle.m_areaShape = SkillAreaShape::Rectangle;
		rectangle.m_areaWidthCm = 150;
		rectangle.m_areaLengthCm = 600;
		Expect(true, GameData::GetSkillReachCm(rectangle) == 600, "rectangle reaches its length");

		// 조준점에 놓는 원은 반지름이 아니라 조준할 수 있는 거리다.
		SRow point;
		point.m_areaShape = SkillAreaShape::Circle;
		point.m_areaAnchor = SkillAreaAnchor::Point;
		point.m_areaRadiusCm = 100;
		point.m_castRangeCm = 800;
		Expect(true, GameData::GetSkillReachCm(point) == 800, "point circle reaches its cast range");

		SRow projectile;
		projectile.m_areaShape = SkillAreaShape::None;
		projectile.m_projectileRangeCm = 1500;
		Expect(true, GameData::GetSkillReachCm(projectile) == 1500, "projectile skill reaches as far as it flies");
	}

	// 스킬 행이 모양과 기준점에 맞는 범위를 만드는지 본다.
	void CheckSkillRow()
	{
		const SCoord2D caster{1000.0, 1000.0};
		const SCoord2D aimNorth{1000.0, 1500.0};

		SRow circle;
		circle.m_areaShape = SkillAreaShape::Circle;
		circle.m_areaAnchor = SkillAreaAnchor::Caster;
		circle.m_areaRadiusCm = 300;
		Expect(true, Hits(circle, caster, aimNorth, {1300.0, 1000.0}, 0.0), "caster circle is centered on the caster");
		Expect(false, Hits(circle, caster, aimNorth, {1000.0, 1500.0}, 0.0), "caster circle ignores the aim point");
		Expect(true, Hits(circle, caster, caster, {1300.0, 1000.0}, 0.0), "circle needs no direction");
		circle.m_areaAnchor = SkillAreaAnchor::Point;
		Expect(true, Hits(circle, caster, aimNorth, {1000.0, 1800.0}, 0.0), "point circle is centered on the aim point");
		Expect(false, Hits(circle, caster, aimNorth, {1000.0, 1100.0}, 0.0), "point circle leaves the caster");
		Expect(true, Hits(circle, caster, aimNorth, {1000.0, 1840.0}, 40.0), "tolerance is added to the body radius");

		SRow cone;
		cone.m_areaShape = SkillAreaShape::Cone;
		cone.m_areaAnchor = SkillAreaAnchor::Caster;
		cone.m_areaRadiusCm = 350;
		cone.m_areaAngleDeg = 120;
		Expect(true, Hits(cone, caster, aimNorth, {1000.0, 1300.0}, 0.0), "cone opens toward the aim point");
		Expect(false, Hits(cone, caster, aimNorth, {1000.0, 700.0}, 0.0), "cone misses behind the caster");
		// 조준점의 거리는 방향만 정한다. 범위의 길이는 표의 반지름이다.
		Expect(false, Hits(cone, caster, aimNorth, {1000.0, 1400.0}, 0.0), "cone length comes from the table");
		Expect(false, Hits(cone, caster, caster, {1000.0, 1300.0}, 0.0), "cone without direction");

		SRow rectangle;
		rectangle.m_areaShape = SkillAreaShape::Rectangle;
		rectangle.m_areaAnchor = SkillAreaAnchor::Caster;
		rectangle.m_areaWidthCm = 150;
		rectangle.m_areaLengthCm = 600;
		Expect(true, Hits(rectangle, caster, aimNorth, {1070.0, 1600.0}, 0.0), "rectangle extends toward the aim point");
		Expect(false, Hits(rectangle, caster, aimNorth, {1600.0, 1070.0}, 0.0), "rectangle misses the side");
		Expect(false, Hits(rectangle, caster, caster, {1000.0, 1300.0}, 0.0), "rectangle without direction");

		SRow none;
		none.m_areaShape = SkillAreaShape::None;
		Expect(false, GameData::MakeSkillHitArea(none, caster, aimNorth).has_value(), "no shape makes no area");
		// 방향이 필요한 모양은 조준점이 시전자 위치와 같으면 범위를 만들지 못한다. 원은 만든다.
		Expect(false, GameData::MakeSkillHitArea(cone, caster, caster).has_value(), "cone needs a direction");
		Expect(false, GameData::MakeSkillHitArea(rectangle, caster, caster).has_value(), "rectangle needs a direction");
		Expect(true, GameData::MakeSkillHitArea(circle, caster, caster).has_value(), "circle needs no direction");
		// 한 번 만든 범위로 여러 대상을 판정한다.
		const auto area = GameData::MakeSkillHitArea(cone, caster, aimNorth);
		Expect(true, area.has_value() && GameCoreLib::Geometry::OverlapsCircle(*area, {1000.0, 1300.0}, 0.0) &&
			GameCoreLib::Geometry::OverlapsCircle(*area, {1100.0, 1250.0}, 0.0) &&
			!GameCoreLib::Geometry::OverlapsCircle(*area, {1300.0, 1000.0}, 0.0),
			"one area judges many targets");
	}
}

namespace
{
	[[nodiscard]]
	bool IsBounds(const GameCoreLib::Geometry::SShape &area, SCoord2D min, SCoord2D max)
	{
		SCoord2D outMin;
		SCoord2D outMax;
		GameCoreLib::Geometry::GetShapeBounds(area, outMin, outMax);
		constexpr double kEpsilon = 1e-9;
		return std::abs(outMin.m_xCm - min.m_xCm) < kEpsilon && std::abs(outMin.m_yCm - min.m_yCm) < kEpsilon &&
			std::abs(outMax.m_xCm - max.m_xCm) < kEpsilon && std::abs(outMax.m_yCm - max.m_yCm) < kEpsilon;
	}

	void CheckBounds()
	{
		Expect(true, IsBounds(GameCoreLib::Geometry::MakeCircle({100.0, -50.0}, 250.0), {-150.0, -300.0}, {350.0, 200.0}), "circle bounds");
		// 부채꼴은 방향과 각도와 무관하게 반지름의 원을 감싼다.
		Expect(true, IsBounds(GameCoreLib::Geometry::MakeCone(kOrigin, kNorth, 350.0, 120.0), {-350.0, -350.0}, {350.0, 350.0}),
			"cone bounds");
		// 동쪽 직사각형: 길이는 x로, 폭의 절반은 y로 뻗는다.
		Expect(true, IsBounds(GameCoreLib::Geometry::MakeRectangle({10.0, 20.0}, kEast, 150.0, 600.0), {10.0, -55.0}, {610.0, 95.0}),
			"east rectangle bounds");
		// 대각선 직사각형(방향 (0.6, 0.8), 길이 500, 폭 100): 끝점 (300, 400), 옆으로 x 40, y 30.
		Expect(true, IsBounds(GameCoreLib::Geometry::MakeRectangle(kOrigin, {0.6, 0.8}, 100.0, 500.0), {-40.0, -30.0}, {340.0, 430.0}),
			"diagonal rectangle bounds");
		// 서쪽으로 가는 캡슐: 끝점이 시작점보다 작아도 최소·최대를 고른다. 굵기는 모든 방향으로 더한다.
		Expect(true, IsBounds(GameCoreLib::Geometry::MakeCapsule({0.0, 0.0}, {-60.0, 0.0}, 60.0), {-120.0, -60.0}, {60.0, 60.0}),
			"capsule bounds");
		// 길이 0인 캡슐은 원이다.
		Expect(true, IsBounds(GameCoreLib::Geometry::MakeCapsule({5.0, 5.0}, {5.0, 5.0}, 60.0), {-55.0, -55.0}, {65.0, 65.0}),
			"zero length capsule bounds");
	}

	[[nodiscard]]
	bool IsNear(SCoord2D actual, SCoord2D expected)
	{
		constexpr double kEpsilon = 1e-9;
		return std::abs(actual.m_xCm - expected.m_xCm) < kEpsilon && std::abs(actual.m_yCm - expected.m_yCm) < kEpsilon;
	}

	void CheckClipRay()
	{
		// 맵 경계 -1000 ~ 1000.
		const SCoord2D min{-1000.0, -1000.0};
		const SCoord2D max{1000.0, 1000.0};
		// 경계 안에서 끝나면 그대로 간다.
		Expect(true, IsNear(GameCoreLib::Geometry::ClipRayToBounds(kOrigin, kEast, 500.0, min, max), {500.0, 0.0}), "ray inside bounds");
		// 동쪽으로 1500이면 x 경계에서 자른다.
		Expect(true, IsNear(GameCoreLib::Geometry::ClipRayToBounds(kOrigin, kEast, 1500.0, min, max), {1000.0, 0.0}), "ray clipped east");
		// 대각선 (0.6, 0.8)로 1500: y 경계(1000)가 먼저라 길이 1250, (750, 1000)에서 자른다. x, y를 따로 자르면 (900, 1000)이 된다.
		Expect(true, IsNear(GameCoreLib::Geometry::ClipRayToBounds(kOrigin, {0.6, 0.8}, 1500.0, min, max), {750.0, 1000.0}),
			"diagonal ray keeps its direction");
		// 서남쪽 (-0.8, -0.6)으로 (500, 0)에서 2000: x 경계(-1000)까지 1875, y 경계(-1000)까지 1666.67이라 y에서 자른다.
		Expect(true, IsNear(GameCoreLib::Geometry::ClipRayToBounds({500.0, 0.0}, {-0.8, -0.6}, 2000.0, min, max),
			{500.0 - 0.8 * (1000.0 / 0.6), -1000.0}), "ray clipped on the nearer negative edge");
		// 경계 위에서 바깥으로 쏘면 그 자리다.
		Expect(true, IsNear(GameCoreLib::Geometry::ClipRayToBounds({1000.0, 0.0}, kEast, 1500.0, min, max), {1000.0, 0.0}),
			"ray from the edge going out stays");
		// 경계 교점의 계산 오차: 이 시작점·방향은 x 교점이 5000.000000000001로 나온다. 섹터 격자가 맵 밖으로 보지 않도록
		// 결과는 경계 안이어야 한다. 시작점과 방향은 오차가 나는 값을 그대로 고정한 것이다.
		const SCoord2D mapMin{-5000.0, -5000.0};
		const SCoord2D mapMax{5000.0, 5000.0};
		const auto edge = GameCoreLib::Geometry::ClipRayToBounds({-3536.0086018023458, 59.48586551536209},
			{0.9723762881484395, 0.23341883867130975}, 10000.0, mapMin, mapMax);
		Expect(true, edge.m_xCm <= mapMax.m_xCm && std::abs(edge.m_xCm - mapMax.m_xCm) < 1e-9, "edge point rounding stays inside");
	}

	void CheckContactDistance()
	{
		// 동쪽으로 (0, 0)에서 (300, 0)까지, 투사체 반지름 30.
		const auto capsule = GameCoreLib::Geometry::MakeCapsule(kOrigin, {300.0, 0.0}, 30.0);
		// 경로 위의 하이에나(170, 0), 반지름 40: 중심 사이가 70이 되는 x 100에서 닿는다.
		const double hyena = GameCoreLib::Geometry::GetCapsuleContactDistance(capsule, {170.0, 0.0}, 40.0);
		Expect(true, std::abs(hyena - 100.0) < 1e-9, "contact on the path");
		// 옆의 우두머리(150, 75), 반지름 60: 중심 거리는 하이에나보다 가깝지만(167.7 < 170) 몸은 x 100.25에서야 닿는다.
		const double alpha = GameCoreLib::Geometry::GetCapsuleContactDistance(capsule, {150.0, 75.0}, 60.0);
		Expect(true, std::abs(alpha - (150.0 - std::sqrt(90.0 * 90.0 - 75.0 * 75.0))) < 1e-9, "contact beside the path");
		Expect(true, hyena < alpha, "first contact is not the nearest center");
		// 시작점에서 이미 닿아 있으면 0 이하다.
		Expect(true, GameCoreLib::Geometry::GetCapsuleContactDistance(capsule, {20.0, 0.0}, 40.0) <= 0.0, "already touching at the start");
	}
}

int main(void)
{
	CheckDirection();
	CheckLerp();
	CheckCircle();
	CheckCone();
	CheckRectangle();
	CheckCapsule();
	CheckSkillReach();
	CheckSkillRow();
	CheckBounds();
	CheckClipRay();
	CheckContactDistance();
	if (g_failures == 0)
	{
		std::printf("PASS: shape\n");
	}
	return g_failures == 0 ? 0 : 1;
}
