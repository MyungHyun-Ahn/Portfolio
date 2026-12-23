#include "pch.h"

namespace GameClientLib
{
	CSelfMovement::CSelfMovement(GameCoreLib::Geometry::SCoord2D start, double speedCmPerSecond) noexcept
		: m_position(start)
		, m_speedCmPerSecond(speedCmPerSecond)
	{
	}

	void CSelfMovement::SetPath(std::vector<GameCoreLib::Geometry::SCoord2D> path) noexcept
	{
		m_path = std::move(path);
		m_movement.SetDestination(m_path.front());
	}

	EMovementStep CSelfMovement::Step(double deltaSeconds) noexcept
	{
		const auto next = m_movement.Update(m_position, m_speedCmPerSecond, deltaSeconds);
		if (!next)
		{
			return EMovementStep::Idle;
		}

		m_position = *next;
		m_movement.OnPositionCommitted(m_position);
		if (m_movement.GetDestination())
		{
			return EMovementStep::Moving;
		}

		m_path.erase(m_path.begin());
		if (m_path.empty())
		{
			return EMovementStep::Arrived;
		}
		m_movement.SetDestination(m_path.front());
		return EMovementStep::ReachedCorner;
	}
}
