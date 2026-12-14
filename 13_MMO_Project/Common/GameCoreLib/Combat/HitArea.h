#pragma once

namespace GameCoreLib::Combat
{
	// 스킬의 판정 범위다. 서버의 검증과 클라이언트의 예측이 같은 코드를 써야 경계에서 어긋나지 않는다.
	// 범위는 시전할 때 한 번 만들고(Make...Area), 대상마다 IsInHitArea로 판정한다. 제곱근과 삼각함수는 만들 때만 쓴다.
	// 대상은 중심과 반지름을 가진 원이고, 원이 범위에 조금이라도 걸치면 맞는다.
	// 경계에 정확히 닿은 경우는 계산 오차로 맞거나 빗나갈 수 있다(축에 나란한 경우는 맞고, 대각선은 빗나갈 수 있다).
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
		Math::SCoord2D m_origin{};
		// 길이 1의 방향이다. 원은 쓰지 않는다.
		Math::SCoord2D m_direction{};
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
	std::optional<Math::SCoord2D> FindDirection(Math::SCoord2D from, Math::SCoord2D to) noexcept;

	// 원 하나만 볼 때 쓴다. Target 스킬의 사거리 검사가 이 함수다(중심 = 시전자, 반지름 = 사거리).
	[[nodiscard]]
	bool IsInCircle(Math::SCoord2D center, double radiusCm, Math::SCoord2D target, double targetRadiusCm) noexcept;

	[[nodiscard]]
	SHitArea MakeCircleArea(Math::SCoord2D center, double radiusCm) noexcept;

	// 부채꼴. apex가 꼭짓점이고 direction(길이 1)이 가운데 방향이다. angleDeg는 전체 각도이고 360 이상이면 원을 만든다.
	[[nodiscard]]
	SHitArea MakeConeArea(Math::SCoord2D apex, Math::SCoord2D direction, double radiusCm, double angleDeg) noexcept;

	// 직사각형. start가 짧은 변의 가운데이고 direction(길이 1)으로 lengthCm만큼 뻗는다. 폭은 좌우로 절반씩이다.
	[[nodiscard]]
	SHitArea MakeRectangleArea(Math::SCoord2D start, Math::SCoord2D direction, double widthCm, double lengthCm) noexcept;

	// 캡슐(양 끝이 둥근 굵은 선분). 투사체가 한 프레임에 지나간 구간이다. radiusCm은 투사체의 반지름이다. 두 점이 같으면 원과 같다.
	[[nodiscard]]
	SHitArea MakeCapsuleArea(Math::SCoord2D start, Math::SCoord2D end, double radiusCm) noexcept;

	[[nodiscard]]
	bool IsInHitArea(const SHitArea &area, Math::SCoord2D target, double targetRadiusCm) noexcept;

	// 캡슐(투사체가 한 프레임에 지나간 구간)의 시작점에서 대상의 몸이 처음 닿는 지점까지의 거리다.
	// 같은 프레임에 들어온 대상을 먼저 닿은 순으로 고를 때 쓴다. 대상이 캡슐에 걸친 경우(IsInHitArea가 true)만 넘긴다.
	// 시작점에서 이미 닿아 있으면 0 이하다. 길이 0인 캡슐(원)은 방향이 없어 모든 대상이 -(투사체 반지름 + 대상 반지름)이다.
	[[nodiscard]]
	double			GetCapsuleContactDistance(const SHitArea &capsule, Math::SCoord2D target, double targetRadiusCm) noexcept;

	// 범위를 감싸는 사각형(축에 나란한)의 최소·최대 좌표다. 범위가 닿을 수 있는 섹터를 고를 때 쓴다.
	// 부채꼴은 반지름의 원을 감싸는 사각형으로 넓게 잡는다. 대상의 몸 반지름은 넣지 않으므로 부르는 쪽이 넓힌다.
	void				GetHitAreaBounds(const SHitArea &area, Math::SCoord2D &outMin, Math::SCoord2D &outMax) noexcept;

	// start에서 direction(길이 1)으로 lengthCm만큼 간 점이다. min~max 사각형(맵 경계)을 넘으면 그 직선이 경계와 만나는 점에서 자른다.
	// x, y를 따로 자르면 방향이 틀어지므로 직선 위에서 자른다. 투사체의 목적지를 정할 때 쓴다. start는 사각형 안이어야 한다.
	// 결과는 항상 사각형 안이다(경계 교점의 계산 오차는 범위 안으로 넣는다).
	[[nodiscard]]
	Math::SCoord2D	ClipRayToBounds(Math::SCoord2D start, Math::SCoord2D direction, double lengthCm, Math::SCoord2D min, Math::SCoord2D max) noexcept;
}
