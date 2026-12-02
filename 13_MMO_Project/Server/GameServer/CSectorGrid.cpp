#include "pch.h"
#include "GameDataEnums.h"
#include "Server/GameDataAll.g.h"
#include "CObject.h"
#include "CSector.h"
#include "CSectorGrid.h"

namespace GameServer
{
	CSectorGrid::CSectorGrid(const GameData::Server::World::SMapSectorLayout &layout, uint32 viewRadius)
		: m_layout(layout)
		, m_viewRadius(viewRadius)
		, m_sectors(static_cast<std::size_t>(layout.m_columns) * layout.m_rows)
	{
	}

	bool CSectorGrid::EnterObject(const CObjectPtr &spObject, GameCoreLib::SCoord2D position)
	{
		const auto cell = FindCell(position);
		if (!cell)
		{
			return false;
		}

		if (!getSector(*cell).EnterObject(spObject))
		{
			return false;
		}

		m_cellsByEntity.emplace(spObject->GetNetEntityId(), *cell);
		if (spObject->GetObjectType() == GameData::EObjectType::Character)
		{
			updateViewerCounts(*cell, true);
		}

		return true;
	}

	bool CSectorGrid::LeaveObject(NetEntityId netEntityId)
	{
		const auto entry = m_cellsByEntity.find(netEntityId);
		if (entry == m_cellsByEntity.end())
		{
			return false;
		}

		const auto cell = entry->second;
		auto &sector = getSector(cell);
		const auto object = sector.GetObjects().find(netEntityId);
		const bool isPlayer = object != sector.GetObjects().end()
			&& object->second->GetObjectType() == GameData::EObjectType::Character;

		m_cellsByEntity.erase(entry);
		if (!sector.LeaveObject(netEntityId))
		{
			return false;
		}

		if (isPlayer)
		{
			updateViewerCounts(cell, false);
		}

		return true;
	}

	const CSector &CSectorGrid::GetSector(SSectorCell cell) const noexcept
	{
		return m_sectors[getSectorSlot(cell)];
	}

	CSector &CSectorGrid::getSector(SSectorCell cell) noexcept
	{
		return m_sectors[getSectorSlot(cell)];
	}

	void CSectorGrid::updateViewerCounts(SSectorCell center, bool isEntering) noexcept
	{
		const auto minX = center.m_x - (std::min)(center.m_x, m_viewRadius);
		const auto minY = center.m_y - (std::min)(center.m_y, m_viewRadius);
		const auto maxX = (std::min)(center.m_x + m_viewRadius, m_layout.m_columns - 1);
		const auto maxY = (std::min)(center.m_y + m_viewRadius, m_layout.m_rows - 1);

		for (uint32 y = minY; y <= maxY; ++y)
		{
			for (uint32 x = minX; x <= maxX; ++x)
			{
				auto &sector = getSector({x, y});
				if (isEntering)
				{
					sector.AddViewer();
				}
				else
				{
					sector.RemoveViewer();
				}
			}
		}
	}
}
