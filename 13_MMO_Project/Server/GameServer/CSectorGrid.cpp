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

	std::optional<SSectorCell> CSectorGrid::LeaveObject(NetEntityId netEntityId)
	{
		const auto entry = m_cellsByEntity.find(netEntityId);
		if (entry == m_cellsByEntity.end())
		{
			return std::nullopt;
		}

		const auto cell = entry->second;
		auto &sector = getSector(cell);
		const auto object = sector.GetObjects().find(netEntityId);
		const bool isPlayer = object != sector.GetObjects().end()
			&& object->second->GetObjectType() == GameData::EObjectType::Character;

		m_cellsByEntity.erase(entry);
		if (!sector.LeaveObject(netEntityId))
		{
			return std::nullopt;
		}

		if (isPlayer)
		{
			updateViewerCounts(cell, false);
		}

		return cell;
	}

	const CSector &CSectorGrid::GetSector(SSectorCell cell) const noexcept
	{
		return m_sectors[getSectorSlot(cell)];
	}

	void CSectorGrid::ForEachObjectInView(SSectorCell center, const ObjectVisitor &visit) const
	{
		uint32 viewMinY = getViewMin(center.m_y);
		uint32 viewMaxY = getViewMax(center.m_y, m_layout.m_rows);
		uint32 viewMinX = getViewMin(center.m_x);
		uint32 viewMaxX = getViewMax(center.m_x, m_layout.m_columns);

		for (uint32 y = viewMinY; y <= viewMaxY; ++y)
		{
			for (uint32 x = viewMinX; x <= viewMaxX; ++x)
			{
				for (const auto &[netEntityId, spObject] : GetSector({x, y}).GetObjects())
				{
					visit(*spObject);
				}
			}
		}
	}

	void CSectorGrid::ForEachPlayerInView(SSectorCell center, const PlayerVisitor &visit) const
	{
		uint32 viewMinY = getViewMin(center.m_y);
		uint32 viewMaxY = getViewMax(center.m_y, m_layout.m_rows);
		uint32 viewMinX = getViewMin(center.m_x);
		uint32 viewMaxX = getViewMax(center.m_x, m_layout.m_columns);

		for (uint32 y = viewMinY; y <= viewMaxY; ++y)
		{
			for (uint32 x = viewMinX; x <= viewMaxX; ++x)
			{
				for (const auto playerId : GetSector({x, y}).GetPlayerIds())
				{
					visit(playerId);
				}
			}
		}
	}

	CSector &CSectorGrid::getSector(SSectorCell cell) noexcept
	{
		return m_sectors[getSectorSlot(cell)];
	}

	void CSectorGrid::updateViewerCounts(SSectorCell center, bool isEntering) noexcept
	{
		uint32 viewMinY = getViewMin(center.m_y);
		uint32 viewMaxY = getViewMax(center.m_y, m_layout.m_rows);
		uint32 viewMinX = getViewMin(center.m_x);
		uint32 viewMaxX = getViewMax(center.m_x, m_layout.m_columns);

		for (uint32 y = viewMinY; y <= viewMaxY; ++y)
		{
			for (uint32 x = viewMinX; x <= viewMaxX; ++x)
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
