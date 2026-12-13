#pragma once

namespace GameData::Client::Skill
{
	struct SSkillRow
	{
		std::uint32_t m_skillId{};
		std::uint32_t m_nameStringId{};
		::GameData::SkillTargeting m_targeting{};
		std::uint32_t m_castRangeCm{};
		::GameData::SkillAreaShape m_areaShape{};
		::GameData::SkillAreaAnchor m_areaAnchor{};
		std::uint32_t m_areaRadiusCm{};
		std::uint32_t m_areaAngleDeg{};
		std::uint32_t m_areaWidthCm{};
		std::uint32_t m_areaLengthCm{};
		std::uint32_t m_maxTargetCount{};
		std::uint32_t m_cooldownMs{};
		std::uint32_t m_castTimeMs{};
		std::uint32_t m_moveLockMs{};
		std::uint32_t m_durationMs{};
		std::uint32_t m_tickIntervalMs{};
		std::uint32_t m_projectileSpeedCmPerSec{};
		std::uint32_t m_projectileRadiusCm{};
		std::uint32_t m_projectileRangeCm{};
		std::optional<std::uint32_t> m_castEffectId{};
		std::optional<std::uint32_t> m_activateEffectId{};
		std::optional<std::uint32_t> m_objectEffectId{};
		std::optional<std::string> m_objectMaterialAssetPath{};

		[[nodiscard]]
		std::uint32_t GetSkillId() const noexcept
		{
			return m_skillId;
		}

		[[nodiscard]]
		std::uint32_t GetNameStringId() const noexcept
		{
			return m_nameStringId;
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

		[[nodiscard]]
		const std::optional<std::uint32_t>& GetCastEffectId() const noexcept
		{
			return m_castEffectId;
		}

		[[nodiscard]]
		const std::optional<std::uint32_t>& GetActivateEffectId() const noexcept
		{
			return m_activateEffectId;
		}

		[[nodiscard]]
		const std::optional<std::uint32_t>& GetObjectEffectId() const noexcept
		{
			return m_objectEffectId;
		}

		[[nodiscard]]
		const std::optional<std::string>& GetObjectMaterialAssetPath() const noexcept
		{
			return m_objectMaterialAssetPath;
		}
	};

	namespace SkillFormat
	{
		inline constexpr std::uint16_t kFormatVersion = 1;
		inline constexpr std::uint8_t kTarget = 2;
		inline constexpr char kTableName[] = "Skill";
		inline constexpr std::uint8_t kSchemaHash[32] =
		{
			0xf4, 0x70, 0x86, 0xf7, 0xc0, 0x7c, 0x36, 0xcf, 0xd5, 0xfa, 0x7f, 0x2b, 0xaa, 0x2f, 0x6d, 0x54,
			0x16, 0xa6, 0x0a, 0x84, 0xf8, 0x7b, 0x78, 0xd7, 0x04, 0x93, 0xca, 0x12, 0xd3, 0xe9, 0x82, 0x06,
		};
	}
}
