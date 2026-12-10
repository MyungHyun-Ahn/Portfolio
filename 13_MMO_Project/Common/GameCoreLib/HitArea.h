#pragma once

namespace GameCoreLib
{
	// 스킬의 판정 범위다. 서버의 검증과 클라이언트의 예측이 같은 코드를 써야 경계에서 어긋나지 않는다.
	// 범위는 시전할 때 한 번 만들고(Make...Area), 대상마다 IsInHitArea로 판정한다. 제곱근과 삼각함수는 만들 때만 쓴다.
	// 대상은 중심과 반지름을 가진 원이고, 원이 범위에 조금이라도 걸치면 맞는다. 딱 닿는 경우도 맞는다.
	// 허용 오차는 인자로 받지 않는다. 부르는 쪽이 대상 반지름에 더해서 넘긴다.

	// 판정 구조체를 만드는 것과 판정을 나눈 이유
	// 1. 판정을 하는 자리를 한곳으로 합칠 수 있다.
	// 2. 범위를 들고 있어야 하는 객체가 있다. (ex. 지속 피해)
	// 3. 대상마다 같은 연산을 반복하지 않는다.
	enum class EHitAreaShape : std::uint8_t
	{
		Circle,
		Cone,
		Rectangle,
		Capsule
	};

	// 맵 위에 놓인 범위 하나다. 모양에 따라 쓰는 값이 다르고, 쓰지 않는 값은 0이다.
	struct SHitArea
	{
		EHitAreaShape m_shape{EHitAreaShape::Circle};
		// 원은 중심, 부채꼴은 꼭짓점, 직사각형과 캡슐은 시작점이다.
		SCoord2D m_origin{};
		// 길이 1의 방향이다. 원은 쓰지 않는다.
		SCoord2D m_direction{};
		// 원과 부채꼴의 반지름, 캡슐의 굵기(선분에서 바깥까지)다.
		double m_radiusCm{};
		// 직사각형과 캡슐이 방향으로 뻗는 길이다.
		double m_lengthCm{};
		// 직사각형의 폭의 절반이다.
		double m_halfWidthCm{};
		// 부채꼴의 절반 각도의 cos와 sin이다.
		double m_cosHalf{};
		double m_sinHalf{};
	};

	// from에서 to를 향하는 길이 1의 방향이다. 두 점이 같으면 방향이 없다.
	[[nodiscard]]
	std::optional<SCoord2D> FindDirection(SCoord2D from, SCoord2D to) noexcept;

	// 원 하나만 볼 때 쓴다. Target 스킬의 사거리 검사가 이 함수다(중심 = 시전자, 반지름 = 사거리).
	[[nodiscard]]
	bool IsInCircle(SCoord2D center, double radiusCm, SCoord2D target, double targetRadiusCm) noexcept;

	[[nodiscard]]
	SHitArea MakeCircleArea(SCoord2D center, double radiusCm) noexcept;

	// 부채꼴. apex가 꼭짓점이고 direction(길이 1)이 가운데 방향이다. angleDeg는 전체 각도이고 360 이상이면 원을 만든다.
	[[nodiscard]]
	SHitArea MakeConeArea(SCoord2D apex, SCoord2D direction, double radiusCm, double angleDeg) noexcept;

	// 직사각형. start가 짧은 변의 가운데이고 direction(길이 1)으로 lengthCm만큼 뻗는다. 폭은 좌우로 절반씩이다.
	[[nodiscard]]
	SHitArea MakeRectangleArea(SCoord2D start, SCoord2D direction, double widthCm, double lengthCm) noexcept;

	// 캡슐(양 끝이 둥근 굵은 선분). 투사체가 한 프레임에 지나간 구간이다. radiusCm은 투사체의 반지름이다. 두 점이 같으면 원과 같다.
	[[nodiscard]]
	SHitArea MakeCapsuleArea(SCoord2D start, SCoord2D end, double radiusCm) noexcept;

	[[nodiscard]]
	bool IsInHitArea(const SHitArea &area, SCoord2D target, double targetRadiusCm) noexcept;

	// 범위를 감싸는 사각형(축에 나란한)의 최소·최대 좌표다. 범위가 닿을 수 있는 섹터를 고를 때 쓴다.
	// 부채꼴은 반지름의 원을 감싸는 사각형으로 넓게 잡는다. 대상의 몸 반지름은 넣지 않으므로 부르는 쪽이 넓힌다.
	void GetHitAreaBounds(const SHitArea &area, SCoord2D &outMin, SCoord2D &outMax) noexcept;
}
