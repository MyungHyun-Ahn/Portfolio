#include "pch.h"

namespace GameClientLib
{
	CClientMovement::CClientMovement(GameCoreLib::Geometry::SCoord2D start, double speedCmPerSecond) noexcept
		: m_position(start)
		, m_speedCmPerSecond(speedCmPerSecond)
	{
	}

	void CClientMovement::SetDestination(GameCoreLib::Geometry::SCoord2D destination) noexcept
	{
		m_movement.SetDestination(destination);
	}

	EMovementStep CClientMovement::Step(double deltaSeconds) noexcept
	{
		const auto next = m_movement.Update(m_position, m_speedCmPerSecond, deltaSeconds);
		if (!next)
		{
			return EMovementStep::Idle;
		}

		m_position = *next;
		m_movement.OnPositionCommitted(m_position);
		return m_movement.GetDestination() ? EMovementStep::Moving : EMovementStep::Arrived;
	}
}
