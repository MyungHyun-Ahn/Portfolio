#pragma once

namespace GameCoreLib::Navigation
{
	// ProjectPoint가 땅 위의 점을 옮기는 거리의 한도다. 뾰족한 땅일수록 정수 점이 드물어 멀리 옮긴다.
	// 커맨드렛(MMOExportNavMesh)이 맵마다 최댓값을 계산해, 이 값을 넘으면 파일을 만들지 않는다.
	inline constexpr double kMaxProjectionCm = 2.0;

	// 맵 하나의 걸을 수 있는 땅이다. 서버와 클라이언트가 같은 파일(GameData/NavMesh/<MapId>.navmesh)을 읽는다.
	// - 함수의 이름과 역할은 UE의 ANavigationData를 따른다.
	// - Load한 뒤에는 바뀌지 않는다. 여러 스레드가 락 없이 하나를 함께 쓴다.
	// - 판정은 모두 정수 cm 점끼리 하므로 계산 오차가 없다. 폴리곤의 변과 꼭짓점 위도 걸을 수 있는 땅이다.
	class CNavMesh
	{
	public:
		// 파일이 없거나, mapId가 다르거나, 길이나 번호가 맞지 않으면 false다. 다른 함수는 Load에 성공한 뒤에 부른다.
		// 폴리곤이 볼록한지, 정점이 도는 방향이 맞는지는 보지 않는다. 파일을 만드는 커맨드렛(MMOExportNavMesh)이 검사한다.
		[[nodiscard]]
		bool Load(const std::filesystem::path& path, std::uint32_t mapId);

		// point가 걸을 수 있는 땅 위면 true다.
		[[nodiscard]]
		bool IsWalkable(Geometry::SIntCoord2D point) const noexcept;

		// point에서 가장 가까운 땅을 찾아, 거기서 가장 가까운 땅 위의 정수 cm 점을 돌려준다. 항상 찾는다.
		// point가 땅 밖이면 point에서 가장 가까운 정수 점과 조금 다를 수 있다.
		[[nodiscard]]
		Geometry::SCoord2D ProjectPoint(Geometry::SCoord2D point) const;

		// start에서 end까지 직선으로 걸어갈 수 없으면 true다. 두 점은 정수 cm여야 하고, 땅 밖의 점이면 막힌 것으로 본다.
		[[nodiscard]]
		bool Raycast(Geometry::SCoord2D start, Geometry::SCoord2D end) const;

		// start에서 end까지 직선으로 가다가 처음 막히는 지점이다. 막히지 않으면 end다. 투사체처럼 벽 앞에서 멈추는 것의 목적지를 구할 때 쓴다.
		// - Raycast와 달리 start는 실수 좌표여도 되고, end는 맵 안이면 땅 밖이어도 된다.
		// - 실수 좌표라 땅에서 조금 벗어날 수 있다. 걸어갈 목적지로는 쓰지 않는다.
		[[nodiscard]]
		Geometry::SCoord2D FindRaycastHit(Geometry::SCoord2D start, Geometry::SCoord2D end) const;

		// start에서 end까지 직선으로 걸어갈 수 있으면 true다. Raycast와 달리 땅에서 kMaxProjectionCm까지 벗어나는 것은 받아들인다.
		// - 직선 위의 점들을 1 cm보다 촘촘하게 뽑아 잰다. 2 cm까지는 반드시 받아들이고, 2.5 cm 이상 벗어나면 반드시 거절한다.
		// - 같은 직선을 걷는 서버와 클라이언트의 좌표를 정수로 옮기면, 모서리를 스치는 길이 Raycast에 막힐 수 있기 때문이다.
		// - start는 걷는 중의 실수 좌표여도 된다. end는 정수 cm여야 하고, 땅 밖이면 false다.
		[[nodiscard]]
		bool CanWalkStraight(Geometry::SCoord2D start, Geometry::SCoord2D end) const;

		// start에서 end까지 꺾이는 점들과 end를 차례로 돌려준다. 이웃한 두 점 사이는 Raycast가 막히지 않는다.
		// 두 점은 ProjectPoint로 고른 점이어야 한다. 땅 밖의 점이면 빈 목록이다.
		[[nodiscard]]
		std::vector<Geometry::SCoord2D> FindPath(Geometry::SCoord2D start, Geometry::SCoord2D end) const;

	private:
		[[nodiscard]]
		bool readPolygons(const std::vector<std::int32_t>& values);
		void buildGrid();

		// from에서 to까지의 직선에서 땅이 끊기지 않고 이어지는 비율이다. 끝까지 이어지면 1이고, from이 땅 밖이면 0이다.
		[[nodiscard]]
		double getWalkableRatio(Geometry::SIntCoord2D from, Geometry::SIntCoord2D to) const;

		// 점이 속한 칸에 걸친 폴리곤들이다. 격자 밖이면 비어 있다.
		[[nodiscard]]
		std::span<const std::int32_t> getCell(Geometry::SIntCoord2D point) const noexcept;
		[[nodiscard]]
		std::int32_t getColumn(double xCm) const noexcept;
		[[nodiscard]]
		std::int32_t getRow(double yCm) const noexcept;

		// 땅 위에서 point와 가장 가까운 점(실수)이다.
		[[nodiscard]]
		Geometry::SCoord2D findNearest(Geometry::SCoord2D point) const noexcept;

	private:
		std::vector<SNavPolygon> m_polygons;

		// 좌표로 폴리곤을 찾는 격자다. 칸마다 그 칸에 걸친 폴리곤의 번호를 가진다.
		Geometry::SIntCoord2D 			m_min;
		Geometry::SIntCoord2D 			m_max;
		std::int32_t 		m_columnCount{};
		std::int32_t 		m_rowCount{};
		std::vector<std::vector<std::int32_t>> m_cells;
	};
}
