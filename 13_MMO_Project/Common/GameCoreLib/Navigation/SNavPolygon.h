#pragma once

namespace GameCoreLib::Navigation
{
	// 이웃 폴리곤으로 지나갈 수 있는 선분이다. 방향은 이 링크를 가진 폴리곤의 변과 같다.
	struct SNavLink
	{
		std::int32_t m_neighbor{};
		Geometry::SIntCoord2D m_start{};
		Geometry::SIntCoord2D m_end{};
	};

	// 볼록 폴리곤이다. 정점은 안쪽이 변의 왼쪽에 오는 방향으로 돈다.
	struct SNavPolygon
	{
		std::vector<Geometry::SIntCoord2D> m_vertices;
		std::vector<SNavLink> m_links;

		// 변과 꼭짓점 위의 점도 안으로 본다.
		[[nodiscard]]
		bool Contains(Geometry::SIntCoord2D point) const noexcept
		{
			Geometry::SIntCoord2D previous = m_vertices.back();
			for (const Geometry::SIntCoord2D vertex : m_vertices)
			{
				if (Geometry::GetSide(previous, vertex, point) < 0)
				{
					return false;
				}
				previous = vertex;
			}
			return true;
		}
	};
}
