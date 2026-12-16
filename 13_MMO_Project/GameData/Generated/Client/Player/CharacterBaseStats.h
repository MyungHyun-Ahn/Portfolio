#pragma once

namespace GameData::Client::Player
{
	struct SCharacterBaseStatsRow
	{
		std::uint32_t m_characterBaseStatsId{};
		std::uint32_t m_moveSpeedCmPerSecond{};
		std::uint32_t m_bodyRadiusCm{};

		[[nodiscard]]
		std::uint32_t GetCharacterBaseStatsId() const noexcept
		{
			return m_characterBaseStatsId;
		}

		[[nodiscard]]
		std::uint32_t GetMoveSpeedCmPerSecond() const noexcept
		{
			return m_moveSpeedCmPerSecond;
		}

		[[nodiscard]]
		std::uint32_t GetBodyRadiusCm() const noexcept
		{
			return m_bodyRadiusCm;
		}
	};

	namespace CharacterBaseStatsFormat
	{
		inline constexpr std::uint16_t kFormatVersion = 1;
		inline constexpr std::uint8_t kTarget = 2;
		inline constexpr char kTableName[] = "CharacterBaseStats";
		inline constexpr std::uint8_t kSchemaHash[32] =
		{
			0x99, 0xea, 0x14, 0x8d, 0x9d, 0x7d, 0x8c, 0x97, 0xad, 0x39, 0xf3, 0x03, 0xfc, 0xa7, 0x93, 0x8b,
			0xe7, 0xcd, 0x12, 0x8e, 0x55, 0x23, 0xa3, 0x24, 0xd5, 0xe9, 0xab, 0xeb, 0x60, 0xa8, 0xb3, 0x17,
		};
	}
}
