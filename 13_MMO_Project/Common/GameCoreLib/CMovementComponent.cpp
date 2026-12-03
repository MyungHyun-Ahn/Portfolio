#include "GameCoreLibPch.h"

namespace GameCoreLib
{
	std::optional<SCoord2D> CMovementComponent::Update(SCoord2D current, double speedCmPerSecond, double tickSeconds) const noexcept
	{
		if (!m_destination)
		{
			return std::nullopt;
		}

		const SCoord2D target = *m_destination;
		const double deltaXCm = target.m_xCm - current.m_xCm;
		const double deltaYCm = target.m_yCm - current.m_yCm;
		const double distanceCm = std::hypot(deltaXCm, deltaYCm);
		const double stepCm = speedCmPerSecond * tickSeconds;
		if (distanceCm <= stepCm)
		{
			return target;
		}
		const double ratio = stepCm / distanceCm;
		return SCoord2D{ current.m_xCm + deltaXCm * ratio, current.m_yCm + deltaYCm * ratio };
	}

	bool CMovementComponent::IsAtDestination(SCoord2D position) const noexcept
	{
		return m_destination && position.m_xCm == m_destination->m_xCm && position.m_yCm == m_destination->m_yCm;
	}

	std::optional<SCoord2D> CMovementComponent::GetDestination() const noexcept
	{
		return m_destination;
	}

	void CMovementComponent::SetDestination(SCoord2D destination) noexcept
	{
		m_destination = destination;
	}

	void CMovementComponent::ClearDestination() noexcept
	{
		m_destination.reset();
	}

	void CMovementComponent::OnPositionCommitted(SCoord2D committedPosition) noexcept
	{
		// 포지션을 확정한 뒤 하는 행동들을 여기에 추가합니다.
		if (IsAtDestination(committedPosition))
		{
			ClearDestination();
		}
	}
}
