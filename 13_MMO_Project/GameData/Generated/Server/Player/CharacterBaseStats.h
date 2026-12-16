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
		std::uint32_t m_bodyRadiusCm{};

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

		[[nodiscard]]
		std::uint32_t GetBodyRadiusCm() const noexcept
		{
			return m_bodyRadiusCm;
		}
	};

	namespace CharacterBaseStatsFormat
	{
		inline constexpr std::uint16_t kFormatVersion = 1;
		inline constexpr std::uint8_t kTarget = 1;
		inline constexpr char kTableName[] = "CharacterBaseStats";
		inline constexpr std::uint8_t kSchemaHash[32] =
		{
			0x75, 0x29, 0xc9, 0x67, 0x08, 0x79, 0x71, 0xd1, 0x89, 0xe1, 0xf7, 0x53, 0xb3, 0x7a, 0x07, 0x74,
			0xe8, 0xab, 0xb2, 0x3c, 0x9c, 0x0e, 0x5a, 0x49, 0x8e, 0x80, 0x8a, 0x0c, 0x65, 0x95, 0xa4, 0x01,
		};
	}
}
