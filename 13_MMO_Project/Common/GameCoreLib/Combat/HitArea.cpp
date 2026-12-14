#include "GameCoreLibPch.h"
#include <algorithm>
#include <numbers>
#include "Combat/HitArea.h"

namespace GameCoreLib::Combat
{
	namespace
	{
		[[nodiscard]]
		double dot(Math::SCoord2D left, Math::SCoord2D right) noexcept
		{
			return left.m_xCm * right.m_xCm + left.m_yCm * right.m_yCm;
		}
	}

	std::optional<Math::SCoord2D> FindDirection(Math::SCoord2D from, Math::SCoord2D to) noexcept
	{
		const Math::SCoord2D offset{to.m_xCm - from.m_xCm, to.m_yCm - from.m_yCm};
		const double length = std::sqrt(dot(offset, offset));
		if (length <= 0.0)
		{
			return std::nullopt;
		}
		return Math::SCoord2D{offset.m_xCm / length, offset.m_yCm / length};
	}

	bool IsInCircle(Math::SCoord2D center, double radiusCm, Math::SCoord2D target, double targetRadiusCm) noexcept
	{
		const Math::SCoord2D offset{target.m_xCm - center.m_xCm, target.m_yCm - center.m_yCm};
		const double reach = radiusCm + targetRadiusCm;
		return dot(offset, offset) <= reach * reach;
	}

	SHitArea MakeCircleArea(Math::SCoord2D center, double radiusCm) noexcept
	{
		SHitArea area;
		area.m_shape = EHitAreaShape::Circle;
		area.m_origin = center;
		area.m_radiusCm = radiusCm;
		return area;
	}

	SHitArea MakeConeArea(Math::SCoord2D apex, Math::SCoord2D direction, double radiusCm, double angleDeg) noexcept
	{
		// 360도는 원이다. 각도 비교로도 같은 답이 나오지만 계산 오차에 기대지 않도록 원으로 만든다.
		if (angleDeg >= 360.0)
		{
			return MakeCircleArea(apex, radiusCm);
		}
		SHitArea area;
		area.m_shape = EHitAreaShape::Cone;
		area.m_origin = apex;
		area.m_direction = direction;
		area.m_radiusCm = radiusCm;
		// 옆변이 격자에 딱 맞는 각도(180도, 270도)에서 옆변에 정확히 닿은 대상을 놓치지 않도록 절반 각도의 값을 맞춘다.
		// cos(90도)는 계산하면 0이 아닌 아주 작은 수가 나오므로 0과 1을 직접 넣는다.
		// 90도를 넘는 절반 각도는 180도에서 뺀 각도로 계산해 cos의 부호만 뒤집는다. 135도가 45도와 같은 크기의 값을 쓰게 된다.
		const double halfDeg = angleDeg * 0.5;
		if (halfDeg == 90.0)
		{
			area.m_cosHalf = 0.0;
			area.m_sinHalf = 1.0;
			return area;
		}
		const double foldedAngle = (halfDeg > 90.0 ? 180.0 - halfDeg : halfDeg) * std::numbers::pi / 180.0;
		area.m_cosHalf = halfDeg > 90.0 ? -std::cos(foldedAngle) : std::cos(foldedAngle);
		area.m_sinHalf = std::sin(foldedAngle);
		return area;
	}

	SHitArea MakeRectangleArea(Math::SCoord2D start, Math::SCoord2D direction, double widthCm, double lengthCm) noexcept
	{
		SHitArea area;
		area.m_shape = EHitAreaShape::Rectangle;
		area.m_origin = start;
		area.m_direction = direction;
		area.m_lengthCm = lengthCm;
		area.m_halfWidthCm = widthCm * 0.5;
		return area;
	}

	SHitArea MakeCapsuleArea(Math::SCoord2D start, Math::SCoord2D end, double radiusCm) noexcept
	{
		// 두 점이 같으면 방향이 없다. 그때는 원이다.
		const auto direction = FindDirection(start, end);
		if (!direction)
		{
			return MakeCircleArea(start, radiusCm);
		}
		SHitArea area;
		area.m_shape = EHitAreaShape::Capsule;
		area.m_origin = start;
		area.m_direction = *direction;
		area.m_radiusCm = radiusCm;
		area.m_lengthCm = dot({end.m_xCm - start.m_xCm, end.m_yCm - start.m_yCm}, *direction);
		return area;
	}

	bool IsInHitArea(const SHitArea &area, Math::SCoord2D target, double targetRadiusCm) noexcept
	{
		if (area.m_shape == EHitAreaShape::Circle)
		{
			return IsInCircle(area.m_origin, area.m_radiusCm, target, targetRadiusCm);
		}

		// 대상의 중심을 범위 기준 좌표(방향으로 along, 옆으로 side)로 옮긴다.
		const Math::SCoord2D offset{target.m_xCm - area.m_origin.m_xCm, target.m_yCm - area.m_origin.m_yCm};
		const double along = dot(offset, area.m_direction);
		const double side = area.m_direction.m_xCm * offset.m_yCm - area.m_direction.m_yCm * offset.m_xCm;

		if (area.m_shape == EHitAreaShape::Cone)
		{
			// 부채꼴은 원의 일부라서 원 밖이면 맞지 않는다.
			const double reach = area.m_radiusCm + targetRadiusCm;
			if (dot(offset, offset) > reach * reach)
			{
				return false;
			}
			// 부채꼴은 방향을 기준으로 좌우가 같으므로 옆 성분의 부호를 버리고 한쪽 옆변만 본다.
			// 옆변의 방향은 (cosHalf, sinHalf)다. 대상의 중심이 옆변보다 방향 쪽에 있으면 각도 안이다.
			const double absSide = std::abs(side);
			if (absSide * area.m_cosHalf <= along * area.m_sinHalf)
			{
				return true;
			}
			// 각도 밖이면 부채꼴에서 가장 가까운 곳은 옆변 위다. 옆변이 꼭짓점에서 시작하므로 대상이 꼭짓점을 덮는 경우도 여기서 맞는다.
			const double onEdge = std::clamp(along * area.m_cosHalf + absSide * area.m_sinHalf, 0.0, area.m_radiusCm);
			const double alongGap = along - onEdge * area.m_cosHalf;
			const double sideGap = absSide - onEdge * area.m_sinHalf;
			return alongGap * alongGap + sideGap * sideGap <= targetRadiusCm * targetRadiusCm;
		}

		// 직사각형과 캡슐은 안쪽에서 대상의 중심에 가장 가까운 점까지의 거리를 본다.
		// 캡슐은 폭이 0인 직사각형(선분)에서 굵기만큼 더 닿는 모양이다.
		const double alongGap = along - std::clamp(along, 0.0, area.m_lengthCm);
		const double sideGap = side - std::clamp(side, -area.m_halfWidthCm, area.m_halfWidthCm);
		const double reach = area.m_shape == EHitAreaShape::Capsule ? area.m_radiusCm + targetRadiusCm : targetRadiusCm;
		return alongGap * alongGap + sideGap * sideGap <= reach * reach;
	}

	double GetCapsuleContactDistance(const SHitArea &capsule, Math::SCoord2D target, double targetRadiusCm) noexcept
	{
		// 대상의 중심을 구간 기준 좌표(방향으로 along, 옆으로 side)로 옮긴다. 투사체의 중심이 구간을 따라 나아갈 때
		// 두 중심 사이가 reach(투사체 반지름 + 대상 반지름)가 되는 첫 지점이 처음 닿는 곳이다.
		const Math::SCoord2D offset{target.m_xCm - capsule.m_origin.m_xCm, target.m_yCm - capsule.m_origin.m_yCm};
		const double along = dot(offset, capsule.m_direction);
		const double side = capsule.m_direction.m_xCm * offset.m_yCm - capsule.m_direction.m_yCm * offset.m_xCm;
		const double reach = capsule.m_radiusCm + targetRadiusCm;
		// 걸친 대상이면 |side| ≤ reach다. 계산 오차로 음수가 되지 않게 0에서 자른다.
		return along - std::sqrt((std::max)(reach * reach - side * side, 0.0));
	}

	void GetHitAreaBounds(const SHitArea &area, Math::SCoord2D &outMin, Math::SCoord2D &outMax) noexcept
	{
		// 원과 부채꼴은 기준점에서 반지름까지다.
		if (area.m_shape == EHitAreaShape::Circle || area.m_shape == EHitAreaShape::Cone)
		{
			outMin = {area.m_origin.m_xCm - area.m_radiusCm, area.m_origin.m_yCm - area.m_radiusCm};
			outMax = {area.m_origin.m_xCm + area.m_radiusCm, area.m_origin.m_yCm + area.m_radiusCm};
			return;
		}

		// 직사각형과 캡슐은 중심선(시작점 → 끝점)을 감싼 뒤 옆으로 닿는 거리만큼 넓힌다.
		// 캡슐은 모든 방향으로 굵기만큼이다. 직사각형은 중심선에 수직으로 폭의 절반만큼 뻗으므로
		// x축으로 |방향의 y 성분| × 폭의 절반, y축으로 |방향의 x 성분| × 폭의 절반이다.
		const Math::SCoord2D end{area.m_origin.m_xCm + area.m_direction.m_xCm * area.m_lengthCm,
			area.m_origin.m_yCm + area.m_direction.m_yCm * area.m_lengthCm};
		double marginX = area.m_radiusCm;
		double marginY = area.m_radiusCm;
		if (area.m_shape == EHitAreaShape::Rectangle)
		{
			marginX = std::abs(area.m_direction.m_yCm) * area.m_halfWidthCm;
			marginY = std::abs(area.m_direction.m_xCm) * area.m_halfWidthCm;
		}
		outMin = {(std::min)(area.m_origin.m_xCm, end.m_xCm) - marginX, (std::min)(area.m_origin.m_yCm, end.m_yCm) - marginY};
		outMax = {(std::max)(area.m_origin.m_xCm, end.m_xCm) + marginX, (std::max)(area.m_origin.m_yCm, end.m_yCm) + marginY};
	}

	Math::SCoord2D ClipRayToBounds(Math::SCoord2D start, Math::SCoord2D direction, double lengthCm, Math::SCoord2D min, Math::SCoord2D max) noexcept
	{
		// 축마다 진행하는 쪽의 경계까지 가는 길이를 구해 가장 짧은 것을 쓴다. 그 축으로 움직이지 않으면 경계에 닿지 않는다.
		double reachCm = lengthCm;
		if (direction.m_xCm > 0.0)
		{
			reachCm = (std::min)(reachCm, (max.m_xCm - start.m_xCm) / direction.m_xCm);
		}
		else if (direction.m_xCm < 0.0)
		{
			reachCm = (std::min)(reachCm, (min.m_xCm - start.m_xCm) / direction.m_xCm);
		}
		if (direction.m_yCm > 0.0)
		{
			reachCm = (std::min)(reachCm, (max.m_yCm - start.m_yCm) / direction.m_yCm);
		}
		else if (direction.m_yCm < 0.0)
		{
			reachCm = (std::min)(reachCm, (min.m_yCm - start.m_yCm) / direction.m_yCm);
		}
		// 경계에서 자른 점은 계산 오차로 경계를 아주 조금(1e-12 cm 수준) 넘을 수 있다. 넘으면 섹터 격자가 맵 밖으로 보므로
		// 마지막에 범위 안으로 넣는다. 오차만 정리하므로 방향은 사실상 그대로다.
		return {std::clamp(start.m_xCm + direction.m_xCm * reachCm, min.m_xCm, max.m_xCm),
			std::clamp(start.m_yCm + direction.m_yCm * reachCm, min.m_yCm, max.m_yCm)};
	}
}
