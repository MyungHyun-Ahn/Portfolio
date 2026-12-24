#pragma once

namespace GameData::Server::Monster
{
	struct SMonsterSkillRow
	{
		std::uint32_t m_monsterSkillId{};
		std::uint32_t m_monsterId{};
		std::uint32_t m_skillId{};
		std::uint32_t m_weight{};

		[[nodiscard]]
		std::uint32_t GetMonsterSkillId() const noexcept
		{
			return m_monsterSkillId;
		}

		[[nodiscard]]
		std::uint32_t GetMonsterId() const noexcept
		{
			return m_monsterId;
		}

		[[nodiscard]]
		std::uint32_t GetSkillId() const noexcept
		{
			return m_skillId;
		}

		[[nodiscard]]
		std::uint32_t GetWeight() const noexcept
		{
			return m_weight;
		}
	};

	namespace MonsterSkillFormat
	{
		inline constexpr std::uint16_t kFormatVersion = 1;
		inline constexpr std::uint8_t kTarget = 1;
		inline constexpr char kTableName[] = "MonsterSkill";
		inline constexpr std::uint8_t kSchemaHash[32] =
		{
			0xf7, 0xda, 0xdb, 0xfb, 0x2d, 0xe9, 0xb3, 0x8e, 0x7e, 0x22, 0x68, 0x18, 0xcf, 0xce, 0xf4, 0x95,
			0x20, 0x89, 0xdc, 0x78, 0x9b, 0x36, 0x4d, 0x38, 0x2d, 0x4f, 0x7f, 0x26, 0xc9, 0x0a, 0x26, 0xad,
		};
	}
}
