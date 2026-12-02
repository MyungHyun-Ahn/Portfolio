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
	};

	namespace MapFormat
	{
		inline constexpr std::uint16_t kFormatVersion = 1;
		inline constexpr std::uint8_t kTarget = 1;
		inline constexpr char kTableName[] = "Map";
		inline constexpr std::uint8_t kSchemaHash[32] =
		{
			0x7f, 0xb4, 0x37, 0x1d, 0xb6, 0x8e, 0xe1, 0xb9, 0x3f, 0x8b, 0x53, 0xa8, 0xb7, 0x23, 0x6b, 0x9e,
			0x51, 0x24, 0xf4, 0x04, 0xe7, 0x32, 0x35, 0xc3, 0x6b, 0x5a, 0x20, 0x39, 0x91, 0xa4, 0x30, 0xeb,
		};
	}
}
