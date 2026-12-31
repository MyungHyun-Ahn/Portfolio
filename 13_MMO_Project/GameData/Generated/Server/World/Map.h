#pragma once

namespace GameData::Server::World
{
	struct SMapRow
	{
		std::uint32_t m_mapId{};
		::GameData::MapType m_mapType{};
		std::int32_t m_minXCm{};
		std::int32_t m_minYCm{};
		std::int32_t m_maxXCm{};
		std::int32_t m_maxYCm{};
		std::int32_t m_spawnXCm{};
		std::int32_t m_spawnYCm{};
		std::uint32_t m_maxUserCount{};
		std::uint32_t m_idleTimeoutSeconds{};
		std::uint32_t m_sectorSizeCm{};
		std::uint32_t m_respawnMapId{};

		[[nodiscard]]
		std::uint32_t GetMapId() const noexcept
		{
			return m_mapId;
		}

		[[nodiscard]]
		::GameData::MapType GetMapType() const noexcept
		{
			return m_mapType;
		}

		[[nodiscard]]
		std::int32_t GetMinXCm() const noexcept
		{
			return m_minXCm;
		}

		[[nodiscard]]
		std::int32_t GetMinYCm() const noexcept
		{
			return m_minYCm;
		}

		[[nodiscard]]
		std::int32_t GetMaxXCm() const noexcept
		{
			return m_maxXCm;
		}

		[[nodiscard]]
		std::int32_t GetMaxYCm() const noexcept
		{
			return m_maxYCm;
		}

		[[nodiscard]]
		std::int32_t GetSpawnXCm() const noexcept
		{
			return m_spawnXCm;
		}

		[[nodiscard]]
		std::int32_t GetSpawnYCm() const noexcept
		{
			return m_spawnYCm;
		}

		[[nodiscard]]
		std::uint32_t GetMaxUserCount() const noexcept
		{
			return m_maxUserCount;
		}

		[[nodiscard]]
		std::uint32_t GetIdleTimeoutSeconds() const noexcept
		{
			return m_idleTimeoutSeconds;
		}

		[[nodiscard]]
		std::uint32_t GetSectorSizeCm() const noexcept
		{
			return m_sectorSizeCm;
		}

		[[nodiscard]]
		std::uint32_t GetRespawnMapId() const noexcept
		{
			return m_respawnMapId;
		}
	};

	namespace MapFormat
	{
		inline constexpr std::uint16_t kFormatVersion = 1;
		inline constexpr std::uint8_t kTarget = 1;
		inline constexpr char kTableName[] = "Map";
		inline constexpr std::uint8_t kSchemaHash[32] =
		{
			0x32, 0x99, 0x78, 0xe8, 0xd9, 0xf9, 0x11, 0xbd, 0xe3, 0x75, 0x80, 0xb2, 0xe2, 0x9d, 0x1f, 0x02,
			0x56, 0x1c, 0x3d, 0x83, 0xca, 0xf7, 0xf6, 0xcf, 0xbb, 0xf7, 0x5e, 0xb7, 0xda, 0xc5, 0xb8, 0x3e,
		};
	}
}
