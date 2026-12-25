#include "pch.h"
#include "Object/CObject.h"
#include "Map/CListPacketManager.h"
#include "Map/Sector/CSector.h"
#include "Map/Sector/CSectorGrid.h"

namespace GameServer::Map::Sector
{
	CSectorGrid::CSectorGrid(CMap &map, const GameData::Server::World::SMapSectorLayout &layout, uint32 viewRadius)
		: m_layout(layout)
		, m_viewRadius(viewRadius)
	{
		const auto sectorCount = static_cast<std::size_t>(layout.m_columns) * layout.m_rows;
		m_sectors.reserve(sectorCount);
		// getSectorSlot()과 같은 행 우선 순서로 만든다.
		for (uint32 y = 0; y < layout.m_rows; ++y)
		{
			for (uint32 x = 0; x < layout.m_columns; ++x)
			{
				m_sectors.emplace_back(map, SSectorCell{x, y});
			}
		}
	}

	bool CSectorGrid::EnterObject(const CObjectPtr &spObject, GameCoreLib::Geometry::SCoord2D position)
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

	Object::CObject *CSectorGrid::FindObject(NetEntityId netEntityId) const
	{
		const auto entry = m_cellsByEntity.find(netEntityId);
		if (entry == m_cellsByEntity.end())
		{
			return nullptr;
		}

		const auto &objects = GetSector(entry->second).GetObjects();
		const auto object = objects.find(netEntityId);
		return object != objects.end() ? object->second.get() : nullptr;
	}

	bool CSectorGrid::IsInView(GameCoreLib::Geometry::SCoord2D viewer, GameCoreLib::Geometry::SCoord2D target) const noexcept
	{
		const auto viewerCell = FindCell(viewer);
		const auto targetCell = FindCell(target);
		if (!viewerCell || !targetCell)
		{
			return false;
		}

		// 칸 번호는 부호가 없어 큰 쪽에서 작은 쪽을 뺀다.
		const uint32 distanceX = viewerCell->m_x > targetCell->m_x ? viewerCell->m_x - targetCell->m_x : targetCell->m_x - viewerCell->m_x;
		const uint32 distanceY = viewerCell->m_y > targetCell->m_y ? viewerCell->m_y - targetCell->m_y : targetCell->m_y - viewerCell->m_y;
		return distanceX <= m_viewRadius && distanceY <= m_viewRadius;
	}

	void CSectorGrid::MoveObject(NetEntityId netEntityId, SSectorCell newCell)
	{
		auto &cell = m_cellsByEntity.find(netEntityId)->second;
		auto &oldSector = getSector(cell);
		// 이전 섹터에서 제거하면 명단의 포인터도 지워지므로 먼저 복사해 둔다.
		const auto spObject = oldSector.GetObjects().find(netEntityId)->second;

		(void)oldSector.LeaveObject(netEntityId);
		(void)getSector(newCell).EnterObject(spObject);
		if (spObject->GetObjectType() == GameData::EObjectType::Character)
		{
			// 이전 섹터의 조회 카운트를 뺀다.
			updateViewerCounts(cell, false);

			// 새 섹터의 조회 카운트를 더한다.
			updateViewerCounts(newCell, true);
		}

		cell = newCell;
	}

	const CSector &CSectorGrid::GetSector(SSectorCell cell) const noexcept
	{
		return m_sectors[getSectorSlot(cell)];
	}

	CListPacketManager &CSectorGrid::GetListPacketManager(SSectorCell cell) noexcept
	{
		return getSector(cell).GetListPacketManager();
	}

	void CSectorGrid::FlushMoveStart()
	{
		for (auto &sector : m_sectors)
		{
			sector.GetListPacketManager().FlushMoveStart();
		}
	}

	void CSectorGrid::ForEachActiveObject(const ActiveObjectVisitor &visit) const
	{
		for (const auto &sector : m_sectors)
		{
			if (!sector.IsActive())
			{
				continue;
			}

			for (const auto &[netEntityId, spObject] : sector.GetObjects())
			{
				visit(*spObject);
			}
		}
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
					if (!visit(*spObject))
					{
						return;
					}
				}
			}
		}
	}

	void CSectorGrid::ForEachObjectInBounds(GameCoreLib::Geometry::SCoord2D min, GameCoreLib::Geometry::SCoord2D max,
		const ObjectVisitor &visit) const
	{
		if (max.m_xCm < m_layout.m_minX || m_layout.m_maxX < min.m_xCm || max.m_yCm < m_layout.m_minY || m_layout.m_maxY < min.m_yCm)
		{
			return;
		}

		// 맵 안으로 자른 좌표만 섹터 번호로 바꿀 수 있다.
		const uint32 minX = getSectorX((std::max)(min.m_xCm, static_cast<double>(m_layout.m_minX)));
		const uint32 maxX = getSectorX((std::min)(max.m_xCm, static_cast<double>(m_layout.m_maxX)));
		const uint32 minY = getSectorY((std::max)(min.m_yCm, static_cast<double>(m_layout.m_minY)));
		const uint32 maxY = getSectorY((std::min)(max.m_yCm, static_cast<double>(m_layout.m_maxY)));

		for (uint32 y = minY; y <= maxY; ++y)
		{
			for (uint32 x = minX; x <= maxX; ++x)
			{
				for (const auto &[netEntityId, spObject] : GetSector({x, y}).GetObjects())
				{
					if (!visit(*spObject))
					{
						return;
					}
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

	void CSectorGrid::ForEachObjectInViewExcept(SSectorCell center, SSectorCell exceptCenter, const ObjectVisitor &visit) const
	{
		forEachSectorInViewExcept(center, exceptCenter, [&visit](const CSector &sector)
		{
			for (const auto &[netEntityId, spObject] : sector.GetObjects())
			{
				if (!visit(*spObject))
				{
					return false;
				}
			}
			return true;
		});
	}

	void CSectorGrid::ForEachPlayerInViewExcept(SSectorCell center, SSectorCell exceptCenter, const PlayerVisitor &visit) const
	{
		forEachSectorInViewExcept(center, exceptCenter, [&visit](const CSector &sector)
		{
			for (const auto playerId : sector.GetPlayerIds())
			{
				visit(playerId);
			}
			return true;
		});
	}

	void CSectorGrid::forEachSectorInViewExcept(SSectorCell center, SSectorCell exceptCenter, const SectorVisitor &visit) const
	{
		uint32 viewMinY = getViewMin(center.m_y);
		uint32 viewMaxY = getViewMax(center.m_y, m_layout.m_rows);
		uint32 viewMinX = getViewMin(center.m_x);
		uint32 viewMaxX = getViewMax(center.m_x, m_layout.m_columns);
		uint32 exceptMinY = getViewMin(exceptCenter.m_y);
		uint32 exceptMaxY = getViewMax(exceptCenter.m_y, m_layout.m_rows);
		uint32 exceptMinX = getViewMin(exceptCenter.m_x);
		uint32 exceptMaxX = getViewMax(exceptCenter.m_x, m_layout.m_columns);

		for (uint32 y = viewMinY; y <= viewMaxY; ++y)
		{
			for (uint32 x = viewMinX; x <= viewMaxX; ++x)
			{
				if (exceptMinX <= x && x <= exceptMaxX && exceptMinY <= y && y <= exceptMaxY)
				{
					continue;
				}

				if (!visit(GetSector({x, y})))
				{
					return;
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