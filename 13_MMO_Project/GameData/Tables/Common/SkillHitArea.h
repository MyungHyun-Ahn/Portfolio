#pragma once

// GameCoreLib(SCoord2D, Shape)과 게임 데이터 열거형을 먼저 포함한 곳에서 쓴다.

namespace GameData
{
	// Skill 표의 한 행이 정한 범위를 맵 위에 놓는다. 행의 모양과 기준점에 따라 범위의 종류와 넘길 값을 고른다.
	// 서버의 검증과 클라이언트의 오토타겟팅 예측이 같은 선택을 하도록 이 함수 하나를 같이 쓴다.
	// caster는 시전자 위치, aim은 조준점이다. 시전할 때 한 번 만들고 대상마다 GameCoreLib::Geometry::OverlapsCircle로 판정한다.
	// 범위 모양이 없는 스킬(Target, 투사체)이거나, 방향이 필요한데 조준점이 시전자 위치와 같으면 값이 없다.
	template<typename TRow>
	[[nodiscard]]
	std::optional<GameCoreLib::Geometry::SShape> MakeSkillHitArea(const TRow &row, GameCoreLib::Geometry::SCoord2D caster,
		GameCoreLib::Geometry::SCoord2D aim) noexcept
	{
		const auto shape = row.GetAreaShape();
		if (shape == SkillAreaShape::Circle)
		{
			// 원은 방향이 없다. 기준점이 Point면 조준점이, Caster면 시전자 위치가 중심이다.
			return GameCoreLib::Geometry::MakeCircle(row.GetAreaAnchor() == SkillAreaAnchor::Point ? aim : caster, row.GetAreaRadiusCm());
		}
		if (shape != SkillAreaShape::Cone && shape != SkillAreaShape::Rectangle)
		{
			return std::nullopt;
		}

		// 부채꼴과 직사각형은 시전자 위치에서 조준점 방향으로 놓는다. 조준점의 거리는 쓰지 않는다.
		const auto direction = GameCoreLib::Geometry::FindDirection(caster, aim);
		if (!direction)
		{
			return std::nullopt;
		}
		if (shape == SkillAreaShape::Cone)
		{
			return GameCoreLib::Geometry::MakeCone(caster, *direction, row.GetAreaRadiusCm(), row.GetAreaAngleDeg());
		}
		return GameCoreLib::Geometry::MakeRectangle(caster, *direction, row.GetAreaWidthCm(), row.GetAreaLengthCm());
	}
}
