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
		std::optional<::GameData::EObjectType> m_skillObjectType{};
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
		const std::optional<::GameData::EObjectType>& GetSkillObjectType() const noexcept
		{
			return m_skillObjectType;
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
			0x55, 0x95, 0x27, 0xfb, 0x03, 0x1d, 0x5b, 0x28, 0x9a, 0xd2, 0x34, 0xad, 0xe5, 0x78, 0x8b, 0x80,
			0x6e, 0xe4, 0xad, 0xed, 0xc9, 0xb7, 0x64, 0x4f, 0x13, 0x63, 0x82, 0xda, 0xf2, 0x33, 0x4f, 0x46,
		};
	}
}
