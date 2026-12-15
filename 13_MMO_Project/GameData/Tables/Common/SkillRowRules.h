#pragma once

namespace GameData
{
	// 한 스킬이 한 번에 맞힐 수 있는 대상 수의 상한이다. ReqSkill의 target_ids와 NotiSkillHit의 hits가 담는 최대 개수(32)와 같아야 한다.
	// 서버는 대상 수 × 타수(AttackCount)도 이 값으로 제한한다(CSkillTable::Validate).
	inline constexpr std::uint32_t kMaxSkillTargetCount = 32;

	// Skill 표 한 행의 열 조합이 맞는지 본다. 서버와 클라이언트의 CSkillTable::Validate()가 같이 쓴다.
	// 쓰지 않는 열은 0이어야 한다. 표만 보고 스킬의 동작을 알 수 있게 하기 위해서다.
	template<typename TRow>
	[[nodiscard]]
	bool IsValidSkillRow(const TRow &row) noexcept
	{
		if (row.GetMaxTargetCount() == 0 || row.GetMaxTargetCount() > kMaxSkillTargetCount)
		{
			return false;
		}

		// 스킬이 맵에 남기는 객체 종류(SkillObjectType)가 그 객체의 열을 정한다. 비어 있으면 객체 없이 즉시 판정한다.
		// 표의 #Allowed가 AreaEffect와 Projectile만 받는다.
		const bool isLasting = row.GetSkillObjectType() == EObjectType::AreaEffect;
		const bool isProjectile = row.GetSkillObjectType() == EObjectType::Projectile;

		// 투사체 열 셋은 투사체일 때만 모두 양수이고, 아니면 모두 0이다.
		if ((row.GetProjectileSpeedCmPerSec() > 0) != isProjectile || (row.GetProjectileRadiusCm() > 0) != isProjectile ||
			(row.GetProjectileRangeCm() > 0) != isProjectile)
		{
			return false;
		}

		// 지속 시간과 피해 간격은 지속 범위일 때만 모두 양수이고, 아니면 모두 0이다. 간격이 지속 시간보다 길 수 없다.
		if ((row.GetDurationMs() > 0) != isLasting || (row.GetTickIntervalMs() > 0) != isLasting ||
			row.GetTickIntervalMs() > row.GetDurationMs())
		{
			return false;
		}

		// 모양마다 쓰는 치수가 다르다. 원과 부채꼴은 반지름, 부채꼴은 각도(1~360), 직사각형은 폭과 길이다.
		const auto shape = row.GetAreaShape();
		const bool hasRadius = shape == SkillAreaShape::Circle || shape == SkillAreaShape::Cone;
		const bool isCone = shape == SkillAreaShape::Cone;
		const bool isRectangle = shape == SkillAreaShape::Rectangle;
		if ((row.GetAreaRadiusCm() > 0) != hasRadius || (row.GetAreaAngleDeg() > 0) != isCone || row.GetAreaAngleDeg() > 360 ||
			(row.GetAreaWidthCm() > 0) != isRectangle || (row.GetAreaLengthCm() > 0) != isRectangle)
		{
			return false;
		}

		// 조준점에 놓는 범위(Point)는 원만 되고, 그때만 조준점까지의 사거리를 쓴다.
		const bool isPoint = row.GetAreaAnchor() == SkillAreaAnchor::Point;
		if (isPoint && shape != SkillAreaShape::Circle)
		{
			return false;
		}

		const bool hasShape = shape != SkillAreaShape::None;
		const bool hasCastRange = row.GetCastRangeCm() > 0;
		switch (row.GetTargeting())
		{
		case SkillTargeting::Target:
			// 대상 하나를 사거리로만 검사한다.
			return !hasShape && !isLasting && !isProjectile && hasCastRange && row.GetMaxTargetCount() == 1;
		case SkillTargeting::AutoTarget:
			// 클라이언트가 고른 대상을 범위로 검사한다. 즉발뿐이다.
			return hasShape && !isLasting && !isProjectile && hasCastRange == isPoint;
		case SkillTargeting::NonTarget:
			// 투사체는 범위 모양 없이 날아가고, 나머지는 범위 안을 서버가 찾는다(즉발 또는 지속).
			if (isProjectile)
			{
				return !hasShape && !isLasting && !hasCastRange;
			}
			return hasShape && hasCastRange == isPoint;
		}
		return false;
	}
}
