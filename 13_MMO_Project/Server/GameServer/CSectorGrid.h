#pragma once

namespace GameServer
{
	struct SSectorCell
	{
		uint32 m_x{};
		uint32 m_y{};
		bool operator==(const SSectorCell &) const = default;
	};

	class CSectorGrid
	{
	public:
		// 테이블에서 검증한 값으로만 생성한다.
		explicit CSectorGrid(const GameData::Server::World::SMapSectorLayout &layout) noexcept
			: m_layout(layout)
		{
		}

		[[nodiscard]]
		std::optional<SSectorCell> FindCell(GameCoreLib::SCoord2D position) const noexcept
		{
			if (!(m_layout.m_minX <= position.m_xCm && position.m_xCm <= m_layout.m_maxX &&
				m_layout.m_minY <= position.m_yCm && position.m_yCm <= m_layout.m_maxY))
			{
				return std::nullopt;
			}

			return SSectorCell{getSectorX(position.m_xCm), getSectorY(position.m_yCm)};
		}

	private:
		[[nodiscard]]
		uint32 getSectorX(double xCm) const noexcept
		{
			return getSectorIndex(xCm, m_layout.m_minX, m_layout.m_columns);
		}

		[[nodiscard]]
		uint32 getSectorY(double yCm) const noexcept
		{
			return getSectorIndex(yCm, m_layout.m_minY, m_layout.m_rows);
		}

		[[nodiscard]]
		uint32 getSectorIndex(double cm, int32 origin, uint32 count) const noexcept
		{
			// 정수 경계 바로 아래의 좌표가 원점 차감 중 다음 셀로 반올림되지 않게 한다.
			const auto offset = static_cast<int64>(std::floor(cm)) - origin;
			return (std::min)(static_cast<uint32>(offset / m_layout.m_sectorSizeCm), count - 1);
		}

	private:
		GameData::Server::World::SMapSectorLayout 	m_layout;

	};
}
