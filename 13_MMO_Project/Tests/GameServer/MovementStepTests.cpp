#include <cmath>
#include <cstdint>
#include <cstdio>
#include <optional>
#include "Geometry/SCoord2D.h"
#include "Movement/CMovementComponent.h"

namespace
{
	struct SCase
	{
		const char *m_pName;
		GameCoreLib::Geometry::SCoord2D m_start, m_target;
		double m_speed, m_seconds;
		GameCoreLib::Geometry::SCoord2D m_expected;
		bool m_arrived;
	};
}

// 각 입력의 후보 좌표와 확정 후 목적지 상태를 검증한다.
int main(void)
{
	const SCase cases[] = {
		{ "same", { 4, -2 }, { 4, -2 }, 20, 0.5, { 4, -2 }, true },
		{ "axis", { 0, 0 }, { 50, 0 }, 20, 0.5, { 10, 0 }, false },
		{ "diagonal", { 0, 0 }, { 30, 40 }, 20, 0.5, { 6, 8 }, false },
		{ "negative", { 8, 10 }, { -22, -30 }, 20, 0.25, { 5, 6 }, false },
		{ "exact", { 1, 2 }, { 7, 10 }, 20, 0.5, { 7, 10 }, true },
		{ "near", { 0, 0 }, { 4, 0 }, 20, 0.5, { 4, 0 }, true },
		{ "zero_speed", { 1, 2 }, { 7, 10 }, 0, 0.5, { 1, 2 }, false },
		{ "zero_time", { 1, 2 }, { 7, 10 }, 20, 0, { 1, 2 }, false }
	};
	int failures = 0;
	for (const SCase &item : cases)
	{
		GameCoreLib::Movement::CMovementComponent movement;
		movement.SetDestination(item.m_target);
		const auto step = movement.Update(item.m_start, item.m_speed, item.m_seconds);
		if (!step)
		{
			std::fprintf(stderr, "FAIL %s: missing step\n", item.m_pName);
			++failures;
			continue;
		}
		const double error = std::hypot(step->m_xCm - item.m_expected.m_xCm, step->m_yCm - item.m_expected.m_yCm);
		if (!(error <= (item.m_arrived ? 0.0 : 1e-12)))
		{
			std::fprintf(stderr, "FAIL %s: unexpected position\n", item.m_pName);
			++failures;
		}
		movement.OnPositionCommitted(*step);
		if (movement.Update(*step, item.m_speed, item.m_seconds).has_value() != !item.m_arrived)
		{
			std::fprintf(stderr, "FAIL %s: unexpected destination state after commit\n", item.m_pName);
			++failures;
		}
	}

	GameCoreLib::Movement::CMovementComponent movement;
	const GameCoreLib::Geometry::SCoord2D current{1, 2};
	const GameCoreLib::Geometry::SCoord2D destination{4, 6};
	const auto &movementView = movement;
	if (movementView.IsAtDestination(destination) || movement.Update(current, 10, 0.5))
	{
		std::fprintf(stderr, "FAIL idle: unexpected step\n");
		++failures;
	}

	if (movementView.GetDestination())
	{
		std::fprintf(stderr, "FAIL idle: unexpected destination\n");
		++failures;
	}

	movement.SetDestination(destination);
	if (!movementView.IsAtDestination(destination))
	{
		std::fprintf(stderr, "FAIL exact destination: arrival not detected\n");
		++failures;
	}
	const auto stored = movementView.GetDestination();
	if (!stored || stored->m_xCm != destination.m_xCm || stored->m_yCm != destination.m_yCm)
	{
		std::fprintf(stderr, "FAIL destination: stored destination was not returned\n");
		++failures;
	}
	const auto arrival = movement.Update(current, 10, 0.5);
	const auto retry = movement.Update(current, 10, 0.5);
	if (!arrival || arrival->m_xCm != destination.m_xCm || arrival->m_yCm != destination.m_yCm
		|| !retry || retry->m_xCm != destination.m_xCm || retry->m_yCm != destination.m_yCm)
	{
		std::fprintf(stderr, "FAIL arrival candidate: destination was not retained\n");
		++failures;
	}
	// 충돌로 한 축만 목적지에 닿은 확정 좌표는 도착이 아니다.
	const GameCoreLib::Geometry::SCoord2D clippedPositions[] = {{4, 5}, {3, 6}};
	for (const auto clipped : clippedPositions)
	{
		if (movementView.IsAtDestination(clipped))
		{
			std::fprintf(stderr, "FAIL clipped position: unexpected arrival\n");
			++failures;
		}
		movement.OnPositionCommitted(clipped);
		const auto next = movement.Update(clipped, 10, 0.5);
		if (!next || next->m_xCm != destination.m_xCm || next->m_yCm != destination.m_yCm)
		{
			std::fprintf(stderr, "FAIL clipped position: destination was not retained\n");
			++failures;
		}
	}
	movement.OnPositionCommitted(destination);
	if (movementView.IsAtDestination(destination) || movement.Update(destination, 10, 0.5) || movementView.GetDestination())
	{
		std::fprintf(stderr, "FAIL committed arrival: destination was not cleared\n");
		++failures;
	}
	return failures == 0 ? 0 : 1;
}
