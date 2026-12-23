#include "GameCoreLibPch.h"

namespace GameCoreLib::Movement
{
	std::optional<Geometry::SCoord2D> CMovementComponent::Update(Geometry::SCoord2D current, double speedCmPerSecond,
		double tickSeconds) noexcept
	{
		if (m_path.empty())
		{
			return std::nullopt;
		}

		// 닿을 수 있는 거쳐 갈 점은 이번 스텝에 지난다.
		double stepCm = speedCmPerSecond * tickSeconds;
		while (m_path.size() > 1 && Geometry::GetDistance(current, m_path.front()) <= stepCm)
		{
			stepCm -= Geometry::GetDistance(current, m_path.front());
			current = m_path.front();
			m_path.erase(m_path.begin());
		}

		const Geometry::SCoord2D target = m_path.front();
		const double deltaXCm = target.m_xCm - current.m_xCm;
		const double deltaYCm = target.m_yCm - current.m_yCm;
		const double distanceCm = std::hypot(deltaXCm, deltaYCm);
		if (distanceCm <= stepCm)
		{
			return target;
		}
		const double ratio = stepCm / distanceCm;
		return Geometry::SCoord2D{ current.m_xCm + deltaXCm * ratio, current.m_yCm + deltaYCm * ratio };
	}

	bool CMovementComponent::IsAtDestination(Geometry::SCoord2D position) const noexcept
	{
		return m_path.size() == 1 && position == m_path.front();
	}

	std::optional<Geometry::SCoord2D> CMovementComponent::GetDestination() const noexcept
	{
		return m_path.empty() ? std::nullopt : std::optional(m_path.back());
	}

	const std::vector<Geometry::SCoord2D>& CMovementComponent::GetPath() const noexcept
	{
		return m_path;
	}

	void CMovementComponent::SetDestination(Geometry::SCoord2D destination) noexcept
	{
		m_path.clear();
		m_path.push_back(destination);
	}

	void CMovementComponent::SetDestinationVia(Geometry::SCoord2D current, Geometry::SCoord2D via,
		Geometry::SCoord2D destination) noexcept
	{
		if (!m_path.empty())
		{
			m_path.pop_back();
		}

		const Geometry::SCoord2D last = m_path.empty() ? current : m_path.back();
		if (via != last)
		{
			m_path.push_back(via);
		}

		if (destination != via)
		{
			m_path.push_back(destination);
		}
	}

	bool CMovementComponent::IsViaAhead(Geometry::SCoord2D current, Geometry::SCoord2D via) const noexcept
	{
		if (m_path.empty())
		{
			return false;
		}
		// via는 마지막 구간에 있다. 그 구간의 시작점에서 목적지 쪽이면 앞이다.
		const Geometry::SCoord2D start = m_path.size() > 1 ? m_path[m_path.size() - 2] : current;
		return Geometry::GetDot(start, m_path.back(), via) >= 0.0;
	}

	double CMovementComponent::GetDistanceToVia(Geometry::SCoord2D current, Geometry::SCoord2D via) const noexcept
	{
		double distanceCm = 0.0;
		// 마지막 목적지는 via로 바뀌므로 빼고 잰다.
		for (std::size_t index = 0; index + 1 < m_path.size(); ++index)
		{
			distanceCm += Geometry::GetDistance(current, m_path[index]);
			current = m_path[index];
		}

		return distanceCm + Geometry::GetDistance(current, via);
	}

	void CMovementComponent::ClearDestination() noexcept
	{
		m_path.clear();
	}

	void CMovementComponent::OnPositionCommitted(Geometry::SCoord2D committedPosition) noexcept
	{
		// 포지션을 확정한 뒤 하는 행동들을 여기에 추가합니다.
		if (IsAtDestination(committedPosition))
		{
			ClearDestination();
		}
	}
}
