#pragma once

namespace GameData::Server::Player
{
	struct SCharacterBaseStatsRow
	{
		std::uint32_t m_characterBaseStatsId{};
		std::uint32_t m_maxHp{};
		std::uint32_t m_attack{};
		std::uint32_t m_defense{};
		std::uint32_t m_moveSpeedCmPerSecond{};

		[[nodiscard]]
		std::uint32_t GetCharacterBaseStatsId() const noexcept
		{
			return m_characterBaseStatsId;
		}

		[[nodiscard]]
		std::uint32_t GetMaxHp() const noexcept
		{
			return m_maxHp;
		}

		[[nodiscard]]
		std::uint32_t GetAttack() const noexcept
		{
			return m_attack;
		}

		[[nodiscard]]
		std::uint32_t GetDefense() const noexcept
		{
			return m_defense;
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
		inline constexpr std::uint8_t kTarget = 1;
		inline constexpr char kTableName[] = "CharacterBaseStats";
		inline constexpr std::uint8_t kSchemaHash[32] =
		{
			0xdb, 0x14, 0xbf, 0x61, 0xe3, 0x48, 0xe3, 0xc8, 0x98, 0xe4, 0xdd, 0x21, 0x3b, 0x5c, 0xf8, 0x51,
			0x2b, 0xbc, 0x87, 0x2a, 0x96, 0x14, 0x62, 0x5c, 0x99, 0x2a, 0xbb, 0x88, 0x55, 0x9b, 0x05, 0x77,
		};
	}
}
