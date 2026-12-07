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
			0xb5, 0x08, 0x50, 0xff, 0x39, 0xc4, 0xfb, 0x08, 0x49, 0x58, 0xe3, 0x4b, 0xc2, 0xe7, 0x91, 0x56,
			0x1a, 0xda, 0x85, 0xe8, 0xed, 0xc5, 0x9d, 0x7a, 0xea, 0xa8, 0xae, 0x25, 0x6d, 0x8b, 0xa5, 0x7f,
		};
	}
}
