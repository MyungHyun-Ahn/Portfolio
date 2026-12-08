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
			0x84, 0x46, 0xe8, 0x68, 0x94, 0x57, 0x85, 0xd2, 0xb4, 0x08, 0x23, 0x3d, 0x98, 0xdc, 0xeb, 0xc1,
			0xd8, 0xd7, 0xed, 0x40, 0xe4, 0x15, 0x8a, 0xbc, 0x41, 0x6e, 0x67, 0x6c, 0xaf, 0x7f, 0x4e, 0x93,
		};
	}
}
