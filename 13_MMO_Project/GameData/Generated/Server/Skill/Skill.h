#pragma once

namespace GameData::Server::Skill
{
	struct SSkillRow
	{
		std::uint32_t m_skillId{};
		::GameData::SkillTargeting m_targeting{};
		std::uint32_t m_castRangeCm{};
		::GameData::SkillAreaShape m_areaShape{};
		::GameData::SkillAreaAnchor m_areaAnchor{};
		std::uint32_t m_areaRadiusCm{};
		std::uint32_t m_areaAngleDeg{};
		std::uint32_t m_areaWidthCm{};
		std::uint32_t m_areaLengthCm{};
		std::uint32_t m_maxTargetCount{};
		std::uint32_t m_damagePercent{};
		std::uint32_t m_attackCount{};
		std::uint32_t m_cooldownMs{};
		std::uint32_t m_castTimeMs{};
		std::uint32_t m_moveLockMs{};
		std::uint32_t m_durationMs{};
		std::uint32_t m_tickIntervalMs{};
		std::uint32_t m_projectileSpeedCmPerSec{};
		std::uint32_t m_projectileRadiusCm{};
		std::uint32_t m_projectileRangeCm{};

		[[nodiscard]]
		std::uint32_t GetSkillId() const noexcept
		{
			return m_skillId;
		}

		[[nodiscard]]
		::GameData::SkillTargeting GetTargeting() const noexcept
		{
			return m_targeting;
		}

		[[nodiscard]]
		std::uint32_t GetCastRangeCm() const noexcept
		{
			return m_castRangeCm;
		}

		[[nodiscard]]
		::GameData::SkillAreaShape GetAreaShape() const noexcept
		{
			return m_areaShape;
		}

		[[nodiscard]]
		::GameData::SkillAreaAnchor GetAreaAnchor() const noexcept
		{
			return m_areaAnchor;
		}

		[[nodiscard]]
		std::uint32_t GetAreaRadiusCm() const noexcept
		{
			return m_areaRadiusCm;
		}

		[[nodiscard]]
		std::uint32_t GetAreaAngleDeg() const noexcept
		{
			return m_areaAngleDeg;
		}

		[[nodiscard]]
		std::uint32_t GetAreaWidthCm() const noexcept
		{
			return m_areaWidthCm;
		}

		[[nodiscard]]
		std::uint32_t GetAreaLengthCm() const noexcept
		{
			return m_areaLengthCm;
		}

		[[nodiscard]]
		std::uint32_t GetMaxTargetCount() const noexcept
		{
			return m_maxTargetCount;
		}

		[[nodiscard]]
		std::uint32_t GetDamagePercent() const noexcept
		{
			return m_damagePercent;
		}

		[[nodiscard]]
		std::uint32_t GetAttackCount() const noexcept
		{
			return m_attackCount;
		}

		[[nodiscard]]
		std::uint32_t GetCooldownMs() const noexcept
		{
			return m_cooldownMs;
		}

		[[nodiscard]]
		std::uint32_t GetCastTimeMs() const noexcept
		{
			return m_castTimeMs;
		}

		[[nodiscard]]
		std::uint32_t GetMoveLockMs() const noexcept
		{
			return m_moveLockMs;
		}

		[[nodiscard]]
		std::uint32_t GetDurationMs() const noexcept
		{
			return m_durationMs;
		}

		[[nodiscard]]
		std::uint32_t GetTickIntervalMs() const noexcept
		{
			return m_tickIntervalMs;
		}

		[[nodiscard]]
		std::uint32_t GetProjectileSpeedCmPerSec() const noexcept
		{
			return m_projectileSpeedCmPerSec;
		}

		[[nodiscard]]
		std::uint32_t GetProjectileRadiusCm() const noexcept
		{
			return m_projectileRadiusCm;
		}

		[[nodiscard]]
		std::uint32_t GetProjectileRangeCm() const noexcept
		{
			return m_projectileRangeCm;
		}
	};

	namespace SkillFormat
	{
		inline constexpr std::uint16_t kFormatVersion = 1;
		inline constexpr std::uint8_t kTarget = 1;
		inline constexpr char kTableName[] = "Skill";
		inline constexpr std::uint8_t kSchemaHash[32] =
		{
			0xf8, 0x8a, 0x9f, 0x0f, 0x7f, 0xd0, 0xe6, 0xcd, 0x5b, 0xe5, 0x76, 0x48, 0xac, 0x66, 0xc7, 0x06,
			0xf9, 0x2b, 0x26, 0x9a, 0xc9, 0x6a, 0x2e, 0xdc, 0x65, 0x78, 0x69, 0x9b, 0xdc, 0x0d, 0x0c, 0x92,
		};
	}
}
