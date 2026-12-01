#include "SCoord2D.h"
#include "MovementStep.h"
#include <cmath>

namespace GameCoreLib
{
	SMovementStep CalculateMovementStep(SCoord2D current, SCoord2D target, double speedCmPerSecond, double tickSeconds) noexcept
	{
		const double dx = target.m_xCm - current.m_xCm;
		const double dy = target.m_yCm - current.m_yCm;
		const double distanceCm = std::hypot(dx, dy);
		const double stepCm = speedCmPerSecond * tickSeconds;
		if (distanceCm <= stepCm)
		{
			return { target, true };
		}
		const double ratio = stepCm / distanceCm;
		return { { current.m_xCm + dx * ratio, current.m_yCm + dy * ratio }, false };
	}
}
