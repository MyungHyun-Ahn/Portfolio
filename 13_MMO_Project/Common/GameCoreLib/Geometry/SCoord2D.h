#pragma once

namespace GameCoreLib::Geometry
{
	struct SCoord2D
	{
		double m_xCm{};
		double m_yCm{};

		bool operator==(const SCoord2D&) const = default;
	};

	// 정수 cm 좌표다. 패킷에 담는 좌표와 같은 단위이고, 계산 오차 없이 판정할 때 쓴다.
	struct SIntCoord2D
	{
		std::int32_t m_xCm{};
		std::int32_t m_yCm{};

		bool operator==(const SIntCoord2D&) const = default;
	};

	// 좌표를 패킷에 담을 정수 cm로 바꾼다. 가장 가까운 정수로 반올림하고, .5는 0에서 먼 쪽으로 간다.
	// 서버와 클라이언트가 같은 규칙을 써야 같은 좌표를 주고받는다.
	[[nodiscard]]
	inline std::int32_t RoundToCm(double valueCm) noexcept
	{
		return static_cast<std::int32_t>(std::lround(valueCm));
	}

	[[nodiscard]]
	inline SIntCoord2D RoundToCm(SCoord2D point) noexcept
	{
		return SIntCoord2D{RoundToCm(point.m_xCm), RoundToCm(point.m_yCm)};
	}

	[[nodiscard]]
	inline SCoord2D ToCoord2D(SIntCoord2D point) noexcept
	{
		return SCoord2D{static_cast<double>(point.m_xCm), static_cast<double>(point.m_yCm)};
	}

	[[nodiscard]]
	inline double GetDistance(SCoord2D from, SCoord2D to) noexcept
	{
		return std::hypot(to.m_xCm - from.m_xCm, to.m_yCm - from.m_yCm);
	}

	// from과 to를 잇는 선분에서 ratio만큼 간 점이다. 0이면 from, 1이면 to다.
	[[nodiscard]]
	inline SCoord2D Lerp(SCoord2D from, SCoord2D to, double ratio) noexcept
	{
		return SCoord2D{std::lerp(from.m_xCm, to.m_xCm, ratio), std::lerp(from.m_yCm, to.m_yCm, ratio)};
	}

	// c가 a에서 b로 가는 직선의 왼쪽이면 양수, 오른쪽이면 음수, 직선 위면 0이다.
	[[nodiscard]]
	inline std::int64_t GetSide(SIntCoord2D a, SIntCoord2D b, SIntCoord2D c) noexcept
	{
		return (static_cast<std::int64_t>(b.m_xCm) - a.m_xCm) * (static_cast<std::int64_t>(c.m_yCm) - a.m_yCm) -
			(static_cast<std::int64_t>(b.m_yCm) - a.m_yCm) * (static_cast<std::int64_t>(c.m_xCm) - a.m_xCm);
	}
	// 직선에 아주 가까운 점은 계산 오차로 부호가 틀릴 수 있다. 정확히 판정하려면 정수 좌표로 부른다.
	[[nodiscard]]
	inline double GetSide(SCoord2D a, SCoord2D b, SCoord2D c) noexcept
	{
		return (b.m_xCm - a.m_xCm) * (c.m_yCm - a.m_yCm) - (b.m_yCm - a.m_yCm) * (c.m_xCm - a.m_xCm);
	}

	// c가 a에서 b로 가는 방향의 앞쪽이면 양수, 뒤쪽이면 음수, 직각이면 0이다.
	[[nodiscard]]
	inline double GetDot(SCoord2D a, SCoord2D b, SCoord2D c) noexcept
	{
		return (b.m_xCm - a.m_xCm) * (c.m_xCm - a.m_xCm) + (b.m_yCm - a.m_yCm) * (c.m_yCm - a.m_yCm);
	}

	// start와 end를 잇는 선분에서 point와 가장 가까운 점이다.
	[[nodiscard]]
	inline SCoord2D FindNearestOnSegment(SCoord2D start, SCoord2D end, SCoord2D point) noexcept
	{
		const double lengthSquared = GetDot(start, end, end);
		const double along = GetDot(start, end, point);
		if (along <= 0.0)
		{
			return start;
		}

		if (along >= lengthSquared)
		{
			return end;
		}

		return Lerp(start, end, along / lengthSquared);
	}
}