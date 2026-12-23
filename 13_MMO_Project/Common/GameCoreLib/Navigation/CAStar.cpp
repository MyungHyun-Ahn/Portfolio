#include "GameCoreLibPch.h"
#include <algorithm>

namespace GameCoreLib::Navigation
{
	namespace
	{
		// from에서 goal로 가는 직선이 링크를 지나는 자리다. 링크를 벗어나면 가까운 쪽 끝이다.
		// A*가 거리를 재는 기준이다. 링크의 가운데로 재면 넓은 폴리곤에서 돌아가는 길을 고르기 쉽다.
		[[nodiscard]]
		Geometry::SCoord2D findCrossing(const SNavLink& link, Geometry::SCoord2D from, Geometry::SCoord2D goal) noexcept
		{
			const Geometry::SCoord2D start = Geometry::ToCoord2D(link.m_start);
			const Geometry::SCoord2D end = Geometry::ToCoord2D(link.m_end);
			const Geometry::SCoord2D direction{goal.m_xCm - from.m_xCm, goal.m_yCm - from.m_yCm};
			// 링크의 두 끝이 직선에서 떨어진 정도다. 왼쪽이 양수다.
			const double startSide = direction.m_xCm * (start.m_yCm - from.m_yCm) - direction.m_yCm * (start.m_xCm - from.m_xCm);
			const double endSide = direction.m_xCm * (end.m_yCm - from.m_yCm) - direction.m_yCm * (end.m_xCm - from.m_xCm);
			if (startSide == endSide)
			{
				return Geometry::FindNearestOnSegment(start, end, from);
			}
			const double ratio = std::clamp(startSide / (startSide - endSide), 0.0, 1.0);
			return Geometry::SCoord2D{start.m_xCm + (end.m_xCm - start.m_xCm) * ratio, start.m_yCm + (end.m_yCm - start.m_yCm) * ratio};
		}
	}

	CAStar::CAStar(const std::vector<SNavPolygon>& polygons) noexcept
		: m_polygons(polygons)
	{
	}

	std::vector<const SNavLink*> CAStar::FindCorridor(std::span<const std::int32_t> startCandidates, Geometry::SIntCoord2D start,
		Geometry::SIntCoord2D end)
	{
		const Geometry::SCoord2D goal = Geometry::ToCoord2D(end);
		m_nodes.assign(m_polygons.size(), SNode{});
		m_openList = {};
		// 변이나 꼭짓점에서 출발하면 그 점에 닿은 폴리곤이 모두 출발지다.
		for (const std::int32_t index : startCandidates)
		{
			if (m_polygons[index].Contains(start))
			{
				m_nodes[index].m_costCm = 0.0;
				m_nodes[index].m_position = Geometry::ToCoord2D(start);
				m_openList.push(SOpenEntry{Geometry::GetDistance(Geometry::ToCoord2D(start), goal), 0.0, index});
			}
		}

		while (!m_openList.empty())
		{
			const SOpenEntry current = m_openList.top();
			m_openList.pop();
			const SNode& node = m_nodes[current.m_polygon];
			if (current.m_costCm > node.m_costCm)
			{
				continue;
			}

			if (m_polygons[current.m_polygon].Contains(end))
			{
				return makeCorridor(current.m_polygon);
			}

			for (const SNavLink& link : m_polygons[current.m_polygon].m_links)
			{
				const Geometry::SCoord2D position = findCrossing(link, node.m_position, goal);
				const double costCm = node.m_costCm + Geometry::GetDistance(node.m_position, position);
				SNode& neighbor = m_nodes[link.m_neighbor];
				if (costCm < neighbor.m_costCm)
				{
					neighbor = SNode{costCm, position, current.m_polygon, &link};
					m_openList.push(SOpenEntry{costCm + Geometry::GetDistance(position, goal), costCm, link.m_neighbor});
				}
			}
		}

		return {};
	}

	std::vector<const SNavLink*> CAStar::makeCorridor(std::int32_t goalPolygon) const
	{
		std::vector<const SNavLink*> corridor;
		for (std::int32_t index = goalPolygon; m_nodes[index].m_pLink != nullptr; index = m_nodes[index].m_parent)
		{
			corridor.push_back(m_nodes[index].m_pLink);
		}

		std::reverse(corridor.begin(), corridor.end());
		return corridor;
	}
}
