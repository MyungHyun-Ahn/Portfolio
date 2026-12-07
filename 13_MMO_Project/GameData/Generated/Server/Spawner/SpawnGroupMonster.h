#pragma once

namespace GameData::Server::Spawner
{
	struct SSpawnGroupMonsterRow
	{
		std::uint32_t m_spawnGroupMonsterId{};
		std::uint32_t m_spawnGroupId{};
		std::uint32_t m_monsterId{};
		std::uint32_t m_count{};

		[[nodiscard]]
		std::uint32_t GetSpawnGroupMonsterId() const noexcept
		{
			return m_spawnGroupMonsterId;
		}

		[[nodiscard]]
		std::uint32_t GetSpawnGroupId() const noexcept
		{
			return m_spawnGroupId;
		}

		[[nodiscard]]
		std::uint32_t GetMonsterId() const noexcept
		{
			return m_monsterId;
		}

		[[nodiscard]]
		std::uint32_t GetCount() const noexcept
		{
			return m_count;
		}
	};

	namespace SpawnGroupMonsterFormat
	{
		inline constexpr std::uint16_t kFormatVersion = 1;
		inline constexpr std::uint8_t kTarget = 1;
		inline constexpr char kTableName[] = "SpawnGroupMonster";
		inline constexpr std::uint8_t kSchemaHash[32] =
		{
			0xc7, 0x83, 0x9f, 0x28, 0x0f, 0xf4, 0xb8, 0xb8, 0x56, 0x37, 0xdb, 0xf3, 0x5a, 0x83, 0x9e, 0xcb,
			0xa6, 0xc4, 0x52, 0x59, 0x2f, 0xe5, 0x8c, 0x7b, 0xc0, 0x46, 0x52, 0x4b, 0x27, 0xa0, 0x1f, 0x86,
		};
	}
}
