#pragma once

namespace GameCoreLib::Navigation
{
	// 내비메시에서 A*로 길을 찾는다. 폴리곤이 노드이고 링크가 간선이다.
	// - 지나갈 링크까지만 고른다. 꺾이는 점은 CNavMesh::FindPath가 구한다.
	// - 탐색 중의 상태를 멤버로 가지므로 여러 스레드가 하나를 함께 쓰지 않는다.
	class CAStar
	{
	public:
		// polygons는 참조로 들고 있는다. 이 객체와 돌려준 링크를 쓰는 동안 바뀌지 않아야 한다.
		explicit CAStar(const std::vector<SNavPolygon>& polygons) noexcept;

		// start에서 end까지 지나갈 링크를 차례로 돌려준다. 길이 없으면 비어 있다.
		// startCandidates는 start가 속할 수 있는 폴리곤들이다(start가 있는 격자 칸).
		[[nodiscard]]
		std::vector<const SNavLink*> FindCorridor(std::span<const std::int32_t> startCandidates, Geometry::SIntCoord2D start,
			Geometry::SIntCoord2D end);

	private:
		// 폴리곤마다 기록하는 상태다.
		struct SNode
		{
			double m_costCm{std::numeric_limits<double>::infinity()};
			// 이 폴리곤에 들어온 자리다.
			Geometry::SCoord2D 		m_position{};
			std::int32_t 			m_parent{-1};
			const SNavLink* 		m_pLink{};
		};

		struct SOpenEntry
		{
			double 			m_totalCm{};
			double 			m_costCm{};
			std::int32_t 	m_polygon{};

			// priority_queue가 가장 짧은 것을 먼저 꺼내도록 뒤집어 비교한다.
			bool operator<(const SOpenEntry& other) const noexcept
			{
				return m_totalCm > other.m_totalCm;
			}
		};

		// goalPolygon에서 출발지까지 거꾸로 따라가며 지나온 링크를 모은다.
		[[nodiscard]]
		std::vector<const SNavLink*> makeCorridor(std::int32_t goalPolygon) const;

	private:
		const std::vector<SNavPolygon>& 	m_polygons;
		std::vector<SNode> 					m_nodes;
		std::priority_queue<SOpenEntry> 	m_openList;
	};
}
