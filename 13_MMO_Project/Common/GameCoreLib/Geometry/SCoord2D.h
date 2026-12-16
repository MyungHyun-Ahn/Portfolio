#pragma once

namespace GameCoreLib::Geometry
{
	struct SCoord2D
	{
		double m_xCm{};
		double m_yCm{};
	};

	// 좌표를 패킷에 담을 정수 cm로 바꾼다. 가장 가까운 정수로 반올림하고, .5는 0에서 먼 쪽으로 간다.
	// 서버와 클라이언트가 같은 규칙을 써야 같은 좌표를 주고받는다.
	[[nodiscard]]
	inline std::int32_t RoundToCm(double valueCm) noexcept
	{
		return static_cast<std::int32_t>(std::lround(valueCm));
	}
}
