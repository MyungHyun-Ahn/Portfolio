#include "GameCoreLibPch.h"
#include <algorithm>

namespace GameCoreLib::Navigation
{
	namespace
	{
		// from에서 링크를 지나 goal까지 가장 짧게 가는 자리다. 곧장 갈 수 있으면 직선이 링크를 지나는 자리다.
		// A*가 거리를 재는 기준이다. 링크의 가운데로 재면 넓은 폴리곤에서 돌아가는 길을 고르기 쉽다.
		[[nodiscard]]
		Geometry::SCoord2D findCrossing(const SNavLink& link, Geometry::SCoord2D from, Geometry::SCoord2D goal) noexcept
		{
			const Geometry::SCoord2D start = Geometry::ToCoord2D(link.m_start);
			const Geometry::SCoord2D end = Geometry::ToCoord2D(link.m_end);
			const Geometry::SCoord2D offset{end.m_xCm - start.m_xCm, end.m_yCm - start.m_yCm};
			// 두 점이 링크를 따라 간 정도(along)와 링크에서 떨어진 정도(away)다. 모두 링크의 길이가 곱해져 있다.
			const double fromAlong = (from.m_xCm - start.m_xCm) * offset.m_xCm + (from.m_yCm - start.m_yCm) * offset.m_yCm;
			const double goalAlong = (goal.m_xCm - start.m_xCm) * offset.m_xCm + (goal.m_yCm - start.m_yCm) * offset.m_yCm;
			const double fromAway = std::abs((from.m_xCm - start.m_xCm) * offset.m_yCm - (from.m_yCm - start.m_yCm) * offset.m_xCm);
			const double goalAway = std::abs((goal.m_xCm - start.m_xCm) * offset.m_yCm - (goal.m_yCm - start.m_yCm) * offset.m_xCm);
			if (fromAway + goalAway == 0.0)
			{
				return Geometry::FindNearestOnSegment(start, end, from);
			}
			// 두 점이 링크의 같은 쪽에 있으면 goal을 반대쪽으로 접어 직선을 긋는 것과 같다. 떨어진 정도의 비로 나누면 된다.
			const double lengthSquared = offset.m_xCm * offset.m_xCm + offset.m_yCm * offset.m_yCm;
			const double ratio = std::clamp((fromAlong * goalAway + goalAlong * fromAway) / ((fromAway + goalAway) * lengthSquared), 0.0, 1.0);
			return Geometry::SCoord2D{start.m_xCm + offset.m_xCm * ratio, start.m_yCm + offset.m_yCm * ratio};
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
