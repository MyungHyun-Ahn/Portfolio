#include <cmath>
#include <cstdio>
#include "GameCoreLibPch.h"
#include "Geometry/SCoord2D.h"
#include "Movement/CMovementComponent.h"
#include "CClientMovement.h"

namespace
{
	bool CheckPath(GameCoreLib::Geometry::SCoord2D start, GameCoreLib::Geometry::SCoord2D target, double speed, double seconds,
		int expectedTick)
	{
		GameCoreLib::Movement::CMovementComponent reference;
		GameClientLib::CClientMovement client(start, speed);
		reference.SetDestination(target);
		client.SetDestination(target);
		auto position = start;
		for (int tick = 1; tick <= expectedTick + 1; ++tick)
		{
			const auto next = reference.Update(position, speed, seconds);
			const bool arrived = next && reference.IsAtDestination(*next);
			if (next)
			{
				position = *next;
				reference.OnPositionCommitted(position);
			}
			const auto result = client.Step(seconds);
			const auto actual = client.GetPosition();
			const auto destination = client.GetDestination();
			if (destination.has_value() != (tick < expectedTick)
				|| (destination && (destination->m_xCm != target.m_xCm || destination->m_yCm != target.m_yCm)))
				return false;
			std::printf("tick=%d reference=(%.17g,%.17g) client=(%.17g,%.17g) arrived=%d/%d\n",
				tick, position.m_xCm, position.m_yCm, actual.m_xCm, actual.m_yCm, arrived, result == GameClientLib::EMovementStep::Arrived);
			if (position.m_xCm != actual.m_xCm || position.m_yCm != actual.m_yCm || arrived != (tick == expectedTick)
				|| arrived != (result == GameClientLib::EMovementStep::Arrived) || !next != (result == GameClientLib::EMovementStep::Idle))
				return false;
		}
		return true;
	}

	// 같은 경과 시간을 한 번에 진행하든 여러 번에 나눠 진행하든 도착 전 위치는 같다(부동소수 오차 안).
	// 클라이언트가 서버 틱보다 잘게(렌더 프레임마다) 진행해도 되는 근거다.
	bool CheckSplitSteps(GameCoreLib::Geometry::SCoord2D start, GameCoreLib::Geometry::SCoord2D target, double speed, double seconds,
		int splits)
	{
		GameClientLib::CClientMovement coarse(start, speed);
		GameClientLib::CClientMovement fine(start, speed);
		coarse.SetDestination(target);
		fine.SetDestination(target);
		while (coarse.GetDestination())
		{
			const auto coarseResult = coarse.Step(seconds);
			for (int split = 0; split < splits; ++split)
			{
				(void)fine.Step(seconds / splits);
			}
			const auto a = coarse.GetPosition();
			const auto b = fine.GetPosition();
			std::printf("split=%d coarse=(%.17g,%.17g) fine=(%.17g,%.17g)\n", splits, a.m_xCm, a.m_yCm, b.m_xCm, b.m_yCm);
			if (std::abs(a.m_xCm - b.m_xCm) > 1e-9 || std::abs(a.m_yCm - b.m_yCm) > 1e-9)
			{
				return false;
			}
			if (coarseResult == GameClientLib::EMovementStep::Arrived)
			{
				return !fine.GetDestination();
			}
		}
		return true;
	}
}

int main(void)
{
	return CheckPath({0, 0}, {50, 0}, 450, 0.05, 3)
		&& CheckPath({10.5, -4.25}, {-26.5, 15.75}, 100, 0.1, 5)
		&& CheckPath({-3, 2}, {-3, 2}, 450, 0.05, 1)
		&& CheckSplitSteps({0, 0}, {300, 400}, 450, 0.05, 3)
		&& CheckSplitSteps({10.5, -4.25}, {-26.5, 15.75}, 100, 0.1, 6) ? 0 : 1;
}
