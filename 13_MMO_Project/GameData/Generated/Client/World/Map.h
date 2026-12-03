#pragma once

namespace GameData::Client::World
{
	struct SMapRow
	{
		std::uint32_t m_mapId{};
		std::string m_levelAssetPath{};
		std::int32_t m_minXCm{};
		std::int32_t m_minYCm{};
		std::int32_t m_maxXCm{};
		std::int32_t m_maxYCm{};

		[[nodiscard]]
		std::uint32_t GetMapId() const noexcept
		{
			return m_mapId;
		}

		[[nodiscard]]
		const std::string& GetLevelAssetPath() const noexcept
		{
			return m_levelAssetPath;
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
	};

	namespace MapFormat
	{
		inline constexpr std::uint16_t kFormatVersion = 1;
		inline constexpr std::uint8_t kTarget = 2;
		inline constexpr char kTableName[] = "Map";
		inline constexpr std::uint8_t kSchemaHash[32] =
		{
			0x6a, 0x4e, 0xa3, 0x10, 0x5d, 0xa1, 0xbc, 0x64, 0x49, 0x57, 0x88, 0xd5, 0xaa, 0x5f, 0x8e, 0x17,
			0x36, 0x71, 0xe8, 0xf8, 0xbe, 0xd5, 0xd5, 0xe5, 0x62, 0xdf, 0x4c, 0x72, 0x5a, 0xa5, 0x3d, 0x14,
		};
	}
}
