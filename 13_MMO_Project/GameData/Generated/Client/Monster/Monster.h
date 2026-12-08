#pragma once

namespace GameData::Client::Monster
{
	struct SMonsterRow
	{
		std::uint32_t m_monsterId{};
		std::uint32_t m_nameStringId{};
		std::optional<std::string> m_meshAssetPath{};
		std::uint32_t m_scalePercent{};
		std::uint32_t m_hitRadiusCm{};

		[[nodiscard]]
		std::uint32_t GetMonsterId() const noexcept
		{
			return m_monsterId;
		}

		[[nodiscard]]
		std::uint32_t GetNameStringId() const noexcept
		{
			return m_nameStringId;
		}

		[[nodiscard]]
		const std::optional<std::string>& GetMeshAssetPath() const noexcept
		{
			return m_meshAssetPath;
		}

		[[nodiscard]]
		std::uint32_t GetScalePercent() const noexcept
		{
			return m_scalePercent;
		}

		[[nodiscard]]
		std::uint32_t GetHitRadiusCm() const noexcept
		{
			return m_hitRadiusCm;
		}
	};

	namespace MonsterFormat
	{
		inline constexpr std::uint16_t kFormatVersion = 1;
		inline constexpr std::uint8_t kTarget = 2;
		inline constexpr char kTableName[] = "Monster";
		inline constexpr std::uint8_t kSchemaHash[32] =
		{
			0xd8, 0x2f, 0xbc, 0xad, 0x4b, 0x1b, 0x10, 0x1a, 0x5d, 0xb8, 0x1a, 0xe8, 0x45, 0xf8, 0x3a, 0x56,
			0xf5, 0x77, 0x4b, 0x87, 0x8b, 0xfa, 0x0b, 0xf0, 0xa2, 0xcd, 0x07, 0x25, 0xb2, 0x25, 0x04, 0x12,
		};
	}
}
