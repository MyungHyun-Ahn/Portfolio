#pragma once

namespace GameData::Server::Monster
{
	struct SMonsterRow
	{
		std::uint32_t m_monsterId{};

		[[nodiscard]]
		std::uint32_t GetMonsterId() const noexcept
		{
			return m_monsterId;
		}
	};

	namespace MonsterFormat
	{
		inline constexpr std::uint16_t kFormatVersion = 1;
		inline constexpr std::uint8_t kTarget = 1;
		inline constexpr char kTableName[] = "Monster";
		inline constexpr std::uint8_t kSchemaHash[32] =
		{
			0x06, 0x29, 0xb1, 0xf1, 0xcd, 0x73, 0x2a, 0xc7, 0x68, 0xb2, 0x07, 0x13, 0xe8, 0x18, 0xce, 0x4a,
			0x83, 0x39, 0x1f, 0x9f, 0x0d, 0x47, 0xe2, 0x58, 0xcf, 0xac, 0x06, 0xc4, 0x41, 0x43, 0x29, 0xa1,
		};
	}
}
