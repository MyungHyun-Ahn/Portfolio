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
	};

	namespace MapFormat
	{
		inline constexpr std::uint16_t kFormatVersion = 1;
		inline constexpr std::uint8_t kTarget = 1;
		inline constexpr char kTableName[] = "Map";
		inline constexpr std::uint8_t kSchemaHash[32] =
		{
			0x27, 0xab, 0xa5, 0xce, 0x05, 0x57, 0xbd, 0xe7, 0xfc, 0x1b, 0x6e, 0x29, 0x42, 0x85, 0xc7, 0x78,
			0xcc, 0xe3, 0xb8, 0xf7, 0x21, 0x5f, 0xcd, 0x3c, 0xc2, 0xb3, 0x59, 0xd0, 0xa9, 0x86, 0x37, 0x93,
		};
	}
}
