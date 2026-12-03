#include <cstdio>
#include "GameCoreLibPch.h"
#include "SCoord2D.h"
#include "CMovementComponent.h"
#include "CClientMovement.h"

namespace
{
	bool CheckPath(GameCoreLib::SCoord2D start, GameCoreLib::SCoord2D target, double speed, double seconds, int expectedTick)
	{
		GameCoreLib::CMovementComponent reference;
		Game::CClientMovement client(start, speed, seconds);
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
			const auto result = client.Step();
			const auto actual = client.GetPosition();
			const auto destination = client.GetDestination();
			if (destination.has_value() != (tick < expectedTick)
				|| (destination && (destination->m_xCm != target.m_xCm || destination->m_yCm != target.m_yCm)))
				return false;
			std::printf("tick=%d reference=(%.17g,%.17g) client=(%.17g,%.17g) arrived=%d/%d\n",
				tick, position.m_xCm, position.m_yCm, actual.m_xCm, actual.m_yCm, arrived, result == Game::EMovementStep::Arrived);
			if (position.m_xCm != actual.m_xCm || position.m_yCm != actual.m_yCm || arrived != (tick == expectedTick)
				|| arrived != (result == Game::EMovementStep::Arrived) || !next != (result == Game::EMovementStep::Idle))
				return false;
		}
		return true;
	}
}

int main(void)
{
	return CheckPath({0, 0}, {50, 0}, 450, 0.05, 3)
		&& CheckPath({10.5, -4.25}, {-26.5, 15.75}, 100, 0.1, 5)
		&& CheckPath({-3, 2}, {-3, 2}, 450, 0.05, 1) ? 0 : 1;
}
