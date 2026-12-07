#pragma once

namespace GameData::Server::Placement
{
	struct SMapSpawnerPlacementRow
	{
		std::uint32_t m_placementId{};
		std::uint32_t m_spawnerId{};
		std::uint32_t m_radiusCm{};

		[[nodiscard]]
		std::uint32_t GetPlacementId() const noexcept
		{
			return m_placementId;
		}

		[[nodiscard]]
		std::uint32_t GetSpawnerId() const noexcept
		{
			return m_spawnerId;
		}

		[[nodiscard]]
		std::uint32_t GetRadiusCm() const noexcept
		{
			return m_radiusCm;
		}
	};

	namespace MapSpawnerPlacementFormat
	{
		inline constexpr std::uint16_t kFormatVersion = 1;
		inline constexpr std::uint8_t kTarget = 1;
		inline constexpr char kTableName[] = "MapSpawnerPlacement";
		inline constexpr std::uint8_t kSchemaHash[32] =
		{
			0x8e, 0xe3, 0xdd, 0x45, 0x26, 0x1d, 0x47, 0x8c, 0xd6, 0xe2, 0x02, 0x2c, 0xfc, 0x9c, 0xe0, 0xe7,
			0x68, 0x74, 0x92, 0x61, 0xc4, 0xf7, 0xf3, 0xf3, 0x6e, 0x92, 0xdf, 0xaa, 0x1e, 0x01, 0x5a, 0x2f,
		};
	}
}
