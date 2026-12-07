#pragma once

namespace GameData::Server::Placement
{
	struct SMapPlacementRow
	{
		std::uint32_t m_placementId{};
		std::uint32_t m_mapId{};
		::GameData::PlacementType m_placementType{};
		std::int32_t m_xCm{};
		std::int32_t m_yCm{};

		[[nodiscard]]
		std::uint32_t GetPlacementId() const noexcept
		{
			return m_placementId;
		}

		[[nodiscard]]
		std::uint32_t GetMapId() const noexcept
		{
			return m_mapId;
		}

		[[nodiscard]]
		::GameData::PlacementType GetPlacementType() const noexcept
		{
			return m_placementType;
		}

		[[nodiscard]]
		std::int32_t GetXCm() const noexcept
		{
			return m_xCm;
		}

		[[nodiscard]]
		std::int32_t GetYCm() const noexcept
		{
			return m_yCm;
		}
	};

	namespace MapPlacementFormat
	{
		inline constexpr std::uint16_t kFormatVersion = 1;
		inline constexpr std::uint8_t kTarget = 1;
		inline constexpr char kTableName[] = "MapPlacement";
		inline constexpr std::uint8_t kSchemaHash[32] =
		{
			0x8c, 0xfc, 0x50, 0xd9, 0x46, 0xd9, 0x30, 0x43, 0x72, 0x24, 0x99, 0xca, 0x4c, 0xca, 0x52, 0xfb,
			0x16, 0xbb, 0x15, 0xef, 0x39, 0x37, 0xee, 0x9d, 0x76, 0x0c, 0x2a, 0x49, 0x10, 0x92, 0x07, 0x52,
		};
	}
}
