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
	};

	namespace MonsterFormat
	{
		inline constexpr std::uint16_t kFormatVersion = 1;
		inline constexpr std::uint8_t kTarget = 1;
		inline constexpr char kTableName[] = "Monster";
		inline constexpr std::uint8_t kSchemaHash[32] =
		{
			0x31, 0x70, 0xf4, 0x50, 0xde, 0x46, 0x08, 0x28, 0x94, 0x96, 0x80, 0x4b, 0xf1, 0x67, 0xc6, 0x2b,
			0x0c, 0xed, 0xdf, 0xaa, 0x70, 0x7f, 0xca, 0xb3, 0xd4, 0x8d, 0xbe, 0x66, 0xca, 0x4e, 0xaf, 0xbf,
		};
	}
}
