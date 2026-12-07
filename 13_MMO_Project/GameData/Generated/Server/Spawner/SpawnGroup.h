#pragma once

namespace GameData::Server::Spawner
{
	struct SSpawnGroupRow
	{
		std::uint32_t m_spawnGroupId{};
		std::string m_description{};

		[[nodiscard]]
		std::uint32_t GetSpawnGroupId() const noexcept
		{
			return m_spawnGroupId;
		}

		[[nodiscard]]
		const std::string& GetDescription() const noexcept
		{
			return m_description;
		}
	};

	namespace SpawnGroupFormat
	{
		inline constexpr std::uint16_t kFormatVersion = 1;
		inline constexpr std::uint8_t kTarget = 1;
		inline constexpr char kTableName[] = "SpawnGroup";
		inline constexpr std::uint8_t kSchemaHash[32] =
		{
			0x9f, 0x7b, 0x6b, 0xcc, 0x1a, 0xb9, 0x43, 0xc0, 0x77, 0x48, 0x00, 0x1b, 0x2b, 0xfb, 0x20, 0x2b,
			0xc4, 0x02, 0x62, 0xb0, 0xe6, 0x97, 0x72, 0xa5, 0x56, 0xc6, 0x9a, 0x25, 0x00, 0xe7, 0x63, 0xc7,
		};
	}
}
