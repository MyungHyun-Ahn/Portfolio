#pragma once

namespace GameData::Server::Spawner
{
	struct SSpawnerRow
	{
		std::uint32_t m_spawnerId{};
		std::uint32_t m_respawnSeconds{};
		std::uint32_t m_spawnGroupId{};

		[[nodiscard]]
		std::uint32_t GetSpawnerId() const noexcept
		{
			return m_spawnerId;
		}

		[[nodiscard]]
		std::uint32_t GetRespawnSeconds() const noexcept
		{
			return m_respawnSeconds;
		}

		[[nodiscard]]
		std::uint32_t GetSpawnGroupId() const noexcept
		{
			return m_spawnGroupId;
		}
	};

	namespace SpawnerFormat
	{
		inline constexpr std::uint16_t kFormatVersion = 1;
		inline constexpr std::uint8_t kTarget = 1;
		inline constexpr char kTableName[] = "Spawner";
		inline constexpr std::uint8_t kSchemaHash[32] =
		{
			0x0e, 0xb4, 0x2f, 0x09, 0x4c, 0x40, 0xeb, 0x71, 0x87, 0x3a, 0x91, 0xb7, 0xcb, 0xcc, 0x19, 0x2d,
			0x9f, 0xd0, 0x8b, 0x8c, 0x63, 0x69, 0x08, 0x58, 0xf4, 0x64, 0xf2, 0x39, 0x90, 0x24, 0x3d, 0x34,
		};
	}
}
