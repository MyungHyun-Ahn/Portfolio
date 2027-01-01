#include <cmath>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <vector>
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

	// 거쳐 갈 점. 속도 10으로 (0, 0)에서 (10, 0)으로 가다가 방향을 바꾼다.
	auto expect = [&failures](bool ok, const char *pMessage)
		{
			if (!ok)
			{
				std::fprintf(stderr, "FAIL via: %s\n", pMessage);
				++failures;
			}
		};
	auto isSame = [](std::optional<GameCoreLib::Geometry::SCoord2D> actual, double xCm, double yCm)
		{
			return actual && std::hypot(actual->m_xCm - xCm, actual->m_yCm - yCm) < 1e-12;
		};
	movement.SetDestination({10, 0});
	movement.SetDestinationVia({4, 0}, {10, 0}, {10, 5});
	movement.SetDestinationVia({4, 0}, {10, 5}, {0, 5});
	expect(isSame(movementView.GetDestination(), 0, 5) && movementView.GetPath().size() == 3, "destination is the last point");
	expect(movementView.GetDistanceToVia({4, 0}, {3, 5}) == 18, "distance follows the remaining points and replaces the destination");
	auto walked = movement.Update({4, 0}, 10, 0.5);
	expect(isSame(walked, 9, 0) && movementView.GetPath().size() == 3, "point ahead is kept");
	walked = movement.Update(*walked, 10, 0.8);
	expect(isSame(walked, 8, 5) && movementView.GetPath().size() == 1, "one step passes two points without losing distance");
	movement.SetDestinationVia(*walked, {5, 5}, {8, 5});
	walked = movement.Update(*walked, 10, 0);
	movement.OnPositionCommitted(*walked);
	expect(isSame(movementView.GetDestination(), 8, 5), "standing on the destination is not an arrival while a point remains");
	walked = movement.Update(*walked, 10, 1);
	movement.OnPositionCommitted(*walked);
	expect(isSame(walked, 8, 5) && !movementView.GetDestination(), "arrival after the last point");
	movement.SetDestinationVia({0, 0}, {1, 0}, {2, 0});
	movement.SetDestination({0, 9});
	expect(movementView.GetPath().size() == 1, "direct destination drops the points");
	movement.ClearDestination();
	expect(movementView.GetPath().empty() && movementView.GetDistanceToVia({0, 0}, {3, 4}) == 5, "clear drops the points");

	// 길이가 0인 구간은 넣지 않는다.
	movement.SetDestinationVia({0, 0}, {0, 0}, {10, 0});
	expect(movementView.GetPath().size() == 1, "via at the current position is not kept");
	movement.SetDestinationVia({0, 0}, {10, 0}, {10, 5});
	movement.SetDestinationVia({0, 0}, {10, 0}, {10, 9});
	expect(movementView.GetPath().size() == 2 && isSame(movementView.GetDestination(), 10, 9), "via at the last remaining point is not repeated");
	movement.SetDestinationVia({0, 0}, {10, 9}, {10, 9});
	expect(movementView.GetPath().size() == 2, "destination at via is not repeated");
	movement.ClearDestination();
	movement.SetDestinationVia({3, 3}, {3, 3}, {3, 3});
	expect(!movementView.GetDestination(), "nowhere to go is a stop");

	// 앞으로 지나갈 자리인지는 마지막 구간으로 본다.
	expect(!movementView.IsViaAhead({0, 0}, {1, 0}), "nothing is ahead while stopped");
	movement.SetDestination({10, 0});
	expect(movementView.IsViaAhead({4, 0}, {5, 0}) && !movementView.IsViaAhead({4, 0}, {3, 0}), "ahead on a direct path");
	movement.SetDestinationVia({4, 0}, {10, 0}, {-5, 0});
	expect(movementView.IsViaAhead({4, 0}, {3, 0}) && !movementView.IsViaAhead({4, 0}, {11, 0}), "ahead on the leg after the remaining point");

	// 같은 시간을 한 번에 가든 나눠 가든 도착 전 위치는 같다. 클라이언트가 서버 틱보다 잘게(렌더 프레임마다) 진행해도 되는 근거다.
	GameCoreLib::Movement::CMovementComponent coarse;
	GameCoreLib::Movement::CMovementComponent fine;
	coarse.SetDestination({-26.5, 15.75});
	fine.SetDestination({-26.5, 15.75});
	GameCoreLib::Geometry::SCoord2D coarsePosition{10.5, -4.25};
	GameCoreLib::Geometry::SCoord2D finePosition = coarsePosition;
	for (int tick = 0; tick < 4; ++tick)
	{
		coarsePosition = *coarse.Update(coarsePosition, 100, 0.1);
		for (int split = 0; split < 6; ++split)
		{
			finePosition = *fine.Update(finePosition, 100, 0.1 / 6);
		}
		expect(std::hypot(coarsePosition.m_xCm - finePosition.m_xCm, coarsePosition.m_yCm - finePosition.m_yCm) < 1e-9,
			"split steps reach the same position");
	}

	return failures == 0 ? 0 : 1;
}
