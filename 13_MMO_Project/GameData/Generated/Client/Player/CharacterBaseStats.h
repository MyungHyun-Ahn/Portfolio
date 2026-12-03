#pragma once

namespace GameData::Client::Player
{
	struct SCharacterBaseStatsRow
	{
		std::uint32_t m_characterBaseStatsId{};
		std::uint32_t m_moveSpeedCmPerSecond{};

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
	};

	namespace CharacterBaseStatsFormat
	{
		inline constexpr std::uint16_t kFormatVersion = 1;
		inline constexpr std::uint8_t kTarget = 2;
		inline constexpr char kTableName[] = "CharacterBaseStats";
		inline constexpr std::uint8_t kSchemaHash[32] =
		{
			0x7f, 0xac, 0xe4, 0x07, 0x64, 0xf7, 0x3f, 0x7b, 0xfc, 0x26, 0x58, 0x5f, 0xab, 0x8a, 0xd4, 0x50,
			0x4b, 0xf7, 0xa3, 0x7f, 0x8f, 0xe8, 0x7f, 0x2a, 0x88, 0x2d, 0xbc, 0x71, 0x64, 0x03, 0x8e, 0x68,
		};
	}
}
