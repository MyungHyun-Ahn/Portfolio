#pragma once

namespace GameData::Server::Monster
{
	struct SMonsterRow
	{
		std::uint32_t m_monsterId{};
		std::uint32_t m_maxHp{};
		std::uint32_t m_attack{};
		std::uint32_t m_defense{};
		std::uint32_t m_hitRadiusCm{};
		std::uint32_t m_moveSpeedCmPerSec{};
		std::uint32_t m_detectRangeCm{};
		std::uint32_t m_chaseRangeCm{};

		[[nodiscard]]
		std::uint32_t GetMonsterId() const noexcept
		{
			return m_monsterId;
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
		std::uint32_t GetHitRadiusCm() const noexcept
		{
			return m_hitRadiusCm;
		}

		[[nodiscard]]
		std::uint32_t GetMoveSpeedCmPerSec() const noexcept
		{
			return m_moveSpeedCmPerSec;
		}

		[[nodiscard]]
		std::uint32_t GetDetectRangeCm() const noexcept
		{
			return m_detectRangeCm;
		}

		[[nodiscard]]
		std::uint32_t GetChaseRangeCm() const noexcept
		{
			return m_chaseRangeCm;
		}
	};

	namespace MonsterFormat
	{
		inline constexpr std::uint16_t kFormatVersion = 1;
		inline constexpr std::uint8_t kTarget = 1;
		inline constexpr char kTableName[] = "Monster";
		inline constexpr std::uint8_t kSchemaHash[32] =
		{
			0x39, 0xab, 0xe7, 0x70, 0x95, 0x2d, 0x52, 0x06, 0x32, 0xd4, 0xa3, 0xfa, 0x83, 0x54, 0xb8, 0x5f,
			0x5b, 0xe0, 0xfa, 0xcb, 0xef, 0x7d, 0xc3, 0x9d, 0x99, 0xce, 0x66, 0x31, 0xc7, 0x92, 0xd9, 0x27,
		};
	}
}
