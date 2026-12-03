#include "pch.h"
#include "GameCoreLibPch.h"
#include "SCoord2D.h"
#include "CMovementComponent.h"
#include "CClientMovement.h"

namespace Game
{
	CClientMovement::CClientMovement(GameCoreLib::SCoord2D start, double speedCmPerSecond, double tickSeconds) noexcept
		: m_position(start)
		, m_speedCmPerSecond(speedCmPerSecond)
		, m_tickSeconds(tickSeconds)
	{
	}

	void CClientMovement::SetDestination(GameCoreLib::SCoord2D destination) noexcept
	{
		m_movement.SetDestination(destination);
	}

	EMovementStep CClientMovement::Step() noexcept
	{
		const auto next = m_movement.Update(m_position, m_speedCmPerSecond, m_tickSeconds);
		if (!next)
			return EMovementStep::Idle;

		m_position = *next;
		m_movement.OnPositionCommitted(m_position);
		return m_movement.GetDestination() ? EMovementStep::Moving : EMovementStep::Arrived;
	}
}
