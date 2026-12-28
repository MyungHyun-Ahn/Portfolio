#include "GameCoreLibPch.h"
#include <chrono>
#include <cstdio>
#include <fstream>
#include <limits>
#include <random>
#include <string>

// 저장소의 13_MMO_Project에서 실행한다(RunNavMesh.cmd). 숲 파일은 GameData/NavMesh/2.navmesh다.
namespace
{
	using GameCoreLib::Geometry::SCoord2D;
	using GameCoreLib::Geometry::SIntCoord2D;
	using GameCoreLib::Navigation::CNavMesh;
	using GameCoreLib::Navigation::SNavLink;
	using GameCoreLib::Navigation::SNavPolygon;

	constexpr std::uint32_t kTestMapId = 7;
	const std::filesystem::path kTestDirectory = "Build/Tests/NavMesh";
	const std::filesystem::path kForestPath = "GameData/NavMesh/2.navmesh";

	int g_failures = 0;

	void Expect(bool condition, const std::string& name)
	{
		if (!condition)
		{
			std::printf("FAIL: %s\n", name.c_str());
			++g_failures;
		}
	}

	[[nodiscard]]
	bool IsSame(SCoord2D left, SCoord2D right)
	{
		return left.m_xCm == right.m_xCm && left.m_yCm == right.m_yCm;
	}

	// 경로가 목적지에서 끝나고, 모든 구간이 막히지 않으며, 길이 0인 구간이 없는지 본다.
	[[nodiscard]]
	bool IsWalkable(const CNavMesh& navMesh, SCoord2D start, SCoord2D end, const std::vector<SCoord2D>& path)
	{
		if (path.empty() || !IsSame(path.back(), end))
		{
			return false;
		}
		for (const SCoord2D point : path)
		{
			if (navMesh.Raycast(start, point) || IsSame(start, point))
			{
				return false;
			}
			start = point;
		}
		return true;
	}

	[[nodiscard]]
	std::int64_t GetDot(SIntCoord2D a, SIntCoord2D b, SIntCoord2D c)
	{
		return (static_cast<std::int64_t>(b.m_xCm) - a.m_xCm) * (static_cast<std::int64_t>(c.m_xCm) - a.m_xCm) +
			(static_cast<std::int64_t>(b.m_yCm) - a.m_yCm) * (static_cast<std::int64_t>(c.m_yCm) - a.m_yCm);
	}

	// 폴리곤들의 맞닿은 변을 찾아 링크를 채운다. 변의 일부만 닿으면 겹치는 부분만 잇는다.
	void ConnectPolygons(std::vector<SNavPolygon>& polygons)
	{
		for (SNavPolygon& polygon : polygons)
		{
			for (std::size_t other = 0; other < polygons.size(); ++other)
			{
				for (std::size_t edge = 0; &polygon != &polygons[other] && edge < polygon.m_vertices.size(); ++edge)
				{
					const SIntCoord2D a = polygon.m_vertices[edge];
					const SIntCoord2D b = polygon.m_vertices[(edge + 1) % polygon.m_vertices.size()];
					const std::vector<SIntCoord2D>& vertices = polygons[other].m_vertices;
					for (std::size_t otherEdge = 0; otherEdge < vertices.size(); ++otherEdge)
					{
						const SIntCoord2D c = vertices[otherEdge];
						const SIntCoord2D d = vertices[(otherEdge + 1) % vertices.size()];
						if (GetSide(a, b, c) != 0 || GetSide(a, b, d) != 0 || GetDot(a, b, c) <= GetDot(a, b, d))
						{
							continue;
						}
						const SIntCoord2D start = GetDot(a, b, d) > 0 ? d : a;
						const SIntCoord2D end = GetDot(a, b, c) < GetDot(a, b, b) ? c : b;
						if (GetDot(a, b, start) < GetDot(a, b, end))
						{
							polygon.m_links.push_back(SNavLink{static_cast<std::int32_t>(other), start, end});
						}
					}
				}
			}
		}
	}

	[[nodiscard]]
	std::vector<std::int32_t> MakeFileValues(std::vector<SNavPolygon> polygons)
	{
		ConnectPolygons(polygons);
		std::vector<std::int32_t> vertices;
		std::vector<std::int32_t> body;
		std::int32_t linkCount = 0;
		for (const SNavPolygon& polygon : polygons)
		{
			body.push_back(static_cast<std::int32_t>(polygon.m_vertices.size()));
			for (const SIntCoord2D vertex : polygon.m_vertices)
			{
				body.push_back(static_cast<std::int32_t>(vertices.size() / 2));
				vertices.insert(vertices.end(), {vertex.m_xCm, vertex.m_yCm});
			}
			body.push_back(static_cast<std::int32_t>(polygon.m_links.size()));
			for (const SNavLink& link : polygon.m_links)
			{
				body.insert(body.end(), {link.m_neighbor, link.m_start.m_xCm, link.m_start.m_yCm, link.m_end.m_xCm,
					link.m_end.m_yCm});
				++linkCount;
			}
		}
		std::vector<std::int32_t> values{0x56414E4D, 1, static_cast<std::int32_t>(kTestMapId),
			static_cast<std::int32_t>(vertices.size() / 2), static_cast<std::int32_t>(polygons.size()), linkCount};
		values.insert(values.end(), vertices.begin(), vertices.end());
		values.insert(values.end(), body.begin(), body.end());
		return values;
	}

	[[nodiscard]]
	bool LoadValues(CNavMesh& outNavMesh, const std::vector<std::int32_t>& values, std::size_t byteCount)
	{
		const std::filesystem::path path = kTestDirectory / "test.navmesh";
		std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(values.data()),
			static_cast<std::streamsize>(byteCount));
		return outNavMesh.Load(path, kTestMapId);
	}

	[[nodiscard]]
	CNavMesh MakeNavMesh(const std::vector<SNavPolygon>& polygons)
	{
		CNavMesh navMesh;
		const std::vector<std::int32_t> values = MakeFileValues(polygons);
		Expect(LoadValues(navMesh, values, values.size() * sizeof(std::int32_t)), "test mesh loads");
		return navMesh;
	}

	[[nodiscard]]
	SNavPolygon MakeRectangle(std::int32_t minX, std::int32_t minY, std::int32_t maxX, std::int32_t maxY)
	{
		return SNavPolygon{{{minX, minY}, {maxX, minY}, {maxX, maxY}, {minX, maxY}}, {}};
	}

	// 0~1000 정사각형의 가운데에 400~600 장애물이 하나 있다.
	[[nodiscard]]
	std::vector<SNavPolygon> MakeOneObstacle()
	{
		return {MakeRectangle(0, 0, 400, 400), MakeRectangle(400, 0, 600, 400), MakeRectangle(600, 0, 1000, 400),
			MakeRectangle(0, 400, 400, 600), MakeRectangle(600, 400, 1000, 600),
			MakeRectangle(0, 600, 400, 1000), MakeRectangle(400, 600, 600, 1000), MakeRectangle(600, 600, 1000, 1000)};
	}

	void CheckLoad()
	{
		const std::vector<std::int32_t> values = MakeFileValues(MakeOneObstacle());
		const std::size_t byteCount = values.size() * sizeof(std::int32_t);
		CNavMesh navMesh;
		Expect(LoadValues(navMesh, values, byteCount), "valid file loads");
		Expect(!navMesh.Load(kTestDirectory / "missing.navmesh", kTestMapId), "missing file fails");
		Expect(!navMesh.Load(kTestDirectory / "test.navmesh", kTestMapId + 1), "other map id fails");
		// 어디에서 잘려도 실패해야 한다.
		bool isAnyLoaded = false;
		for (std::size_t length = 0; length < byteCount; ++length)
		{
			isAnyLoaded = LoadValues(navMesh, values, length) || isAnyLoaded;
		}
		Expect(!isAnyLoaded, "truncated file fails");

		std::vector<std::int32_t> broken = values;
		broken.push_back(0);
		Expect(!LoadValues(navMesh, broken, broken.size() * sizeof(std::int32_t)), "trailing bytes fail");
		// 머리의 값과 첫 폴리곤의 정점 번호, 이웃 번호를 잘못된 값으로 바꾼다.
		const std::size_t firstPolygon = 6 + static_cast<std::size_t>(values[3]) * 2;
		for (const std::size_t position : {std::size_t{0}, std::size_t{1}, std::size_t{3}, std::size_t{4}, std::size_t{5}, firstPolygon,
			firstPolygon + 1, firstPolygon + 5, firstPolygon + 6})
		{
			for (const std::int32_t value : {-1, 0x7FFFFFFF})
			{
				broken = values;
				broken[position] = value;
				Expect(!LoadValues(navMesh, broken, byteCount), "broken value at " + std::to_string(position) + " fails");
			}
		}
	}

	void CheckStraight()
	{
		// 변의 일부만 맞닿은 두 폴리곤(타일 경계). x 500에서 y 200~600만 이어진다.
		const CNavMesh navMesh = MakeNavMesh({MakeRectangle(0, 0, 500, 600), MakeRectangle(500, 200, 1000, 900)});
		Expect(!navMesh.Raycast({100, 400}, {900, 400}), "straight across the tile border");
		Expect(navMesh.Raycast({100, 100}, {900, 100}), "blocked beside the shared part of the border");
		Expect(navMesh.Raycast({100, 100}, {900, 250}), "blocked just below the shared part");
		Expect(!navMesh.Raycast({500, 200}, {500, 900}), "along the border line");
		Expect(!navMesh.Raycast({500, 0}, {500, 900}), "border line covered by two polygons in turn");
		Expect(!navMesh.Raycast({0, 200}, {1000, 200}), "through the end point of the shared part");
		Expect(!navMesh.Raycast({300, 0}, {700, 400}), "diagonal touching the end point of the shared part");
		Expect(navMesh.Raycast({301, 0}, {701, 400}), "diagonal 1 cm past the end point");
		Expect(!navMesh.Raycast({0, 0}, {0, 0}), "zero length at a vertex");
		Expect(navMesh.Raycast({100, 100}, {100, -1}), "end outside");
		Expect(navMesh.Raycast({-1, 100}, {100, 100}), "start outside");
		Expect(navMesh.Raycast({100, 100}, {2147483647.0, -2147483648.0}), "end far outside");

		const std::vector<SCoord2D> straight = navMesh.FindPath({100, 400}, {900, 400});
		Expect(straight.size() == 1 && IsSame(straight[0], {900, 400}), "straight path has only the destination");
		const std::vector<SCoord2D> bent = navMesh.FindPath({100, 0}, {900, 200});
		Expect(bent.size() == 2 && IsSame(bent[0], {500, 200}) && IsSame(bent[1], {900, 200}), "path bends at the end of the shared part");
		Expect(navMesh.FindPath({-1, 0}, {900, 200}).empty() && navMesh.FindPath({100, 0}, {900, 100}).empty(), "no path from outside");
	}

	void CheckOneObstacle()
	{
		const CNavMesh navMesh = MakeNavMesh(MakeOneObstacle());
		Expect(!navMesh.Raycast({0, 400}, {1000, 400}), "along the wall");
		Expect(navMesh.Raycast({0, 401}, {1000, 401}), "1 cm inside the wall");
		Expect(!navMesh.Raycast({300, 500}, {500, 300}), "touching the corner");
		Expect(navMesh.Raycast({301, 500}, {501, 300}), "cutting the corner by 1 cm");
		Expect(navMesh.Raycast({300, 500}, {700, 500}), "through the obstacle");
		Expect(!navMesh.Raycast({600, 400}, {600, 600}), "between two corners along the wall");
		Expect(navMesh.Raycast({400, 400}, {600, 600}), "between opposite corners");

		const std::vector<SCoord2D> path = navMesh.FindPath({300, 450}, {700, 450});
		Expect(IsWalkable(navMesh, {300, 450}, {700, 450}, path), "path around the obstacle is walkable");
		Expect(path.size() == 3 && IsSame(path[0], {400, 400}) && IsSame(path[1], {600, 400}), "path takes the near side");
		// 모서리에서 출발하거나 모서리에 도착해도 같다. 이동하다 꺾이는 점에서 다시 클릭하는 경우다.
		const std::vector<SCoord2D> fromCorner = navMesh.FindPath({400, 400}, {700, 500});
		Expect(fromCorner.size() == 2 && IsSame(fromCorner[0], {600, 400}), "path from a corner");
		const std::vector<SCoord2D> toCorner = navMesh.FindPath({300, 500}, {600, 400});
		Expect(toCorner.size() == 2 && IsSame(toCorner[0], {400, 400}), "path to a corner");
	}

	void CheckRaycastHit()
	{
		// 장애물은 (400, 400)에서 (600, 600)까지이고 땅은 (0, 0)에서 (1000, 1000)까지다.
		const CNavMesh navMesh = MakeNavMesh(MakeOneObstacle());
		Expect(IsSame(navMesh.FindRaycastHit({300, 500}, {700, 500}), {400, 500}), "stops at the obstacle although the end is walkable");
		Expect(IsSame(navMesh.FindRaycastHit({300, 500}, {500, 500}), {400, 500}), "stops at the obstacle when the end is inside it");
		Expect(IsSame(navMesh.FindRaycastHit({300, 300}, {900, 900}), {400, 400}), "stops at the corner");
		Expect(IsSame(navMesh.FindRaycastHit({0, 400}, {1000, 400}), {1000, 400}), "reaches the end along the wall");
		Expect(IsSame(navMesh.FindRaycastHit({100, 100}, {100.25, 350.5}), {100.25, 350.5}), "reaches an end with fractions exactly");
		Expect(IsSame(navMesh.FindRaycastHit({400, 500}, {700, 500}), {400, 500}), "does not move from the wall into it");
		Expect(IsSame(navMesh.FindRaycastHit({250, 300}, {-750, 300}), {0, 300}), "stops at the left border");
		Expect(IsSame(navMesh.FindRaycastHit({250, 750}, {250, 1750}), {250, 1000}), "stops at the upper border");

		// 벽 옆을 걷는 중의 실수 좌표는 반올림하면 땅 밖일 수 있다. 그래도 벽에서 멀어지는 쪽으로는 끝까지 간다.
		Expect(IsSame(navMesh.FindRaycastHit({400.75, 500}, {0.75, 500}), {0.75, 500}), "leaves the wall from a rounded position");
	}

	// 3 x 3칸의 가운데 칸이 막혀 있다. 목적지와 조금 어긋난 방향의 통행 선분을 지나야 가까운 쪽으로 돈다.
	void CheckRing()
	{
		std::vector<SNavPolygon> polygons;
		for (std::int32_t index = 0; index < 9; ++index)
		{
			const std::int32_t xCm = index % 3 * 1000;
			const std::int32_t yCm = index / 3 * 1000;
			if (index != 4)
			{
				polygons.push_back(MakeRectangle(xCm, yCm, xCm + 1000, yCm + 1000));
			}
		}
		const CNavMesh navMesh = MakeNavMesh(polygons);
		const std::vector<SCoord2D> path = navMesh.FindPath({2400, 1300}, {500, 1400});
		Expect(path.size() == 3 && IsSame(path[0], {2000, 1000}) && IsSame(path[1], {1000, 1000}), "path takes the shorter side of the ring");
	}

	void CheckPocket()
	{
		// ㄷ자 벽. 오른쪽(x 800)이 열려 있고 벽의 두께는 100이다. 안쪽은 300~800 x 300~700이다.
		const CNavMesh navMesh = MakeNavMesh({MakeRectangle(0, 0, 1000, 200), MakeRectangle(0, 200, 200, 800),
			MakeRectangle(0, 800, 1000, 1000), MakeRectangle(300, 300, 800, 700), MakeRectangle(800, 200, 1000, 800)});
		const std::vector<SCoord2D> path = navMesh.FindPath({350, 400}, {100, 400});
		Expect(IsWalkable(navMesh, {350, 400}, {100, 400}, path), "path out of the pocket is walkable");
		Expect(path.size() == 4 && IsSame(path[0], {800, 300}) && IsSame(path[1], {800, 200}) && IsSame(path[2], {200, 200}),
			"path leaves through the open side");
	}

	void CheckProjectPoint()
	{
		const CNavMesh navMesh = MakeNavMesh(MakeOneObstacle());
		Expect(IsSame(navMesh.ProjectPoint({123, 45}), {123, 45}), "integer point inside stays");
		Expect(IsSame(navMesh.ProjectPoint({400, 600}), {400, 600}), "corner stays");
		Expect(IsSame(navMesh.ProjectPoint({123.4, 45.6}), {123, 46}), "rounds to the nearest");
		Expect(IsSame(navMesh.ProjectPoint({430, 510}), {400, 510}), "inside the obstacle goes to the nearest wall");
		Expect(IsSame(navMesh.ProjectPoint({-3000, 7000}), {0, 1000}), "far outside goes to the map corner");
		Expect(IsSame(navMesh.ProjectPoint({250, -40000}), {250, 0}), "far outside goes to the map edge");
		Expect(IsSame(navMesh.ProjectPoint({2000000000, 250}), {1000, 250}), "very far outside goes to the map edge");

		// 기울어진 벽. 벽 위의 실수 점을 반올림하면 절반은 벽 밖이다.
		const CNavMesh slanted = MakeNavMesh({SNavPolygon{{{0, 0}, {1000, 0}, {1000, 370}}, {}}});
		for (std::int32_t index = 0; index <= 1000; ++index)
		{
			const double xCm = index + 0.37 * index / 1000.0;
			const SCoord2D onWall{std::min(xCm, 1000.0), std::min(xCm, 1000.0) * 0.37};
			const SCoord2D projected = slanted.ProjectPoint(onWall);
			Expect(!slanted.Raycast(projected, {1000, 0}), "projected wall point is inside");
			Expect(GetDistance(onWall, projected) < 1.0, "projected wall point is near");
		}
		// 길이 1000, 끝의 폭이 10인 뾰족한 모서리. 안의 정수 점이 드물다.
		const CNavMesh needle = MakeNavMesh({SNavPolygon{{{0, 0}, {1000, 3}, {1000, 13}}, {}}});
		const SCoord2D tip = needle.ProjectPoint({30.0, 0.2});
		Expect(!needle.Raycast(tip, {1000, 8}), "projected needle point is inside");
	}

	void CheckWalkStraight()
	{
		const CNavMesh navMesh = MakeNavMesh(MakeOneObstacle());
		Expect(navMesh.Raycast({301, 500}, {501, 300}), "cutting the corner by 1 cm is blocked");
		Expect(navMesh.CanWalkStraight({301, 500}, {501, 300}), "cutting the corner by 1 cm is walkable");
		Expect(!navMesh.CanWalkStraight({305, 500}, {505, 300}), "cutting the corner deeper is not walkable");
		Expect(!navMesh.CanWalkStraight({300, 500}, {700, 500}), "through the obstacle is not walkable");
		Expect(!navMesh.CanWalkStraight({300, 400}, {500, 401}), "end off the ground is not walkable");
		Expect(navMesh.CanWalkStraight({399.5, 400.3}, {300, 400}), "start is a walking position");

		// 뾰족한 끝이 100 cm 떨어진 땅을 가리킨다. 끝이 가늘어도 그 너머가 땅에 가깝지는 않다.
		const CNavMesh pointed = MakeNavMesh({SNavPolygon{{{0, 0}, {1000, 5}, {0, 10}}, {}}, MakeRectangle(1100, 0, 1200, 10)});
		Expect(!pointed.CanWalkStraight({900, 5}, {1150, 5}), "beyond a sharp tip is not walkable");

		// 6시간 시험(20261224-0058)에서 거절된 두 요청의 서버 좌표와 클라이언트 좌표다. 나무 모서리를 0.05 cm 스친다.
		CNavMesh forest;
		Expect(forest.Load(kForestPath, 2), "forest loads");
		Expect(forest.Raycast({897, -1205}, {881, -1190}), "grazing the first tree is blocked");
		Expect(forest.CanWalkStraight({897, -1205}, {881, -1190}), "grazing the first tree is walkable");
		Expect(forest.Raycast({-2513, 1830}, {-2532, 1841}), "grazing the second tree is blocked");
		Expect(forest.CanWalkStraight({-2513, 1830}, {-2532, 1841}), "grazing the second tree is walkable");
	}

	// 숲 파일을 CNavMesh와 따로 읽는다. 폴리곤을 격자 없이 모두 비교하는 데 쓴다.
	[[nodiscard]]
	std::vector<SNavPolygon> ReadForest()
	{
		std::ifstream file(kForestPath, std::ios::binary);
		std::vector<std::int32_t> values(std::filesystem::file_size(kForestPath) / sizeof(std::int32_t));
		file.read(reinterpret_cast<char*>(values.data()), static_cast<std::streamsize>(values.size() * sizeof(std::int32_t)));
		std::vector<SNavPolygon> polygons(static_cast<std::size_t>(values[4]));
		std::size_t position = 6 + static_cast<std::size_t>(values[3]) * 2;
		for (SNavPolygon& polygon : polygons)
		{
			for (std::int32_t count = values[position++]; count > 0; --count)
			{
				const std::size_t vertex = 6 + static_cast<std::size_t>(values[position++]) * 2;
				polygon.m_vertices.push_back(SIntCoord2D{values[vertex], values[vertex + 1]});
			}
			position += 1 + static_cast<std::size_t>(values[position]) * 5;
		}
		return polygons;
	}

	// 점에서 폴리곤까지의 거리다. 안이면 0이다.
	[[nodiscard]]
	double GetDistanceToPolygon(const SNavPolygon& polygon, SCoord2D point)
	{
		bool isInside = true;
		double nearest = std::numeric_limits<double>::infinity();
		for (std::size_t index = 0; index < polygon.m_vertices.size(); ++index)
		{
			const SIntCoord2D a = polygon.m_vertices[index];
			const SIntCoord2D b = polygon.m_vertices[(index + 1) % polygon.m_vertices.size()];
			const SCoord2D edge{static_cast<double>(b.m_xCm) - a.m_xCm, static_cast<double>(b.m_yCm) - a.m_yCm};
			const SCoord2D offset{point.m_xCm - a.m_xCm, point.m_yCm - a.m_yCm};
			isInside = isInside && edge.m_xCm * offset.m_yCm - edge.m_yCm * offset.m_xCm >= 0.0;
			const double ratio = std::min(1.0, std::max(0.0, (edge.m_xCm * offset.m_xCm + edge.m_yCm * offset.m_yCm) /
				(edge.m_xCm * edge.m_xCm + edge.m_yCm * edge.m_yCm)));
			nearest = std::min(nearest, std::hypot(offset.m_xCm - edge.m_xCm * ratio, offset.m_yCm - edge.m_yCm * ratio));
		}
		return isInside ? 0.0 : nearest;
	}

	[[nodiscard]]
	double GetDistanceToForest(const std::vector<SNavPolygon>& polygons, SCoord2D point)
	{
		double nearest = std::numeric_limits<double>::infinity();
		for (const SNavPolygon& polygon : polygons)
		{
			nearest = std::min(nearest, GetDistanceToPolygon(polygon, point));
		}
		return nearest;
	}

	void CheckForest()
	{
		CNavMesh navMesh;
		if (!navMesh.Load(kForestPath, 2))
		{
			Expect(false, "forest loads");
			return;
		}
		const std::vector<SNavPolygon> polygons = ReadForest();
		std::mt19937 random(20261223);
		std::uniform_real_distribution<double> anywhere(-5200.0, 5200.0);

		// 1. ProjectPoint를 모든 폴리곤과 비교한다. 결과는 땅 위에 있고, 가장 가까운 땅보다 2 cm 넘게 멀지 않다.
		std::vector<SCoord2D> points;
		for (std::int32_t index = 0; index < 3000; ++index)
		{
			const SCoord2D point{anywhere(random), anywhere(random)};
			const SCoord2D projected = navMesh.ProjectPoint(point);
			points.push_back(projected);
			Expect(GetDistanceToForest(polygons, projected) == 0.0, "projected point is on the forest");
			Expect(GetDistance(point, projected) < GetDistanceToForest(polygons, point) + 2.0, "projected point is the nearest");
			Expect(IsSame(navMesh.ProjectPoint(projected), projected), "projecting twice changes nothing");
		}

		// 2. 경로의 모든 구간이 막히지 않고, 구간 위의 점이 모두 땅 위에 있다. 걷는 좌표와 ProjectPoint 결과의 거리도 잰다.
		double maxProjectedCm = 0.0;
		std::size_t cornerCount = 0;
		std::size_t maxCornerCount = 0;
		std::size_t grazeCount = 0;
		std::uniform_real_distribution<double> unit(0.0, 1.0);
		for (std::size_t index = 0; index + 1 < points.size(); ++index)
		{
			const SCoord2D start = points[index];
			const SCoord2D end = points[index + 1];
			const std::vector<SCoord2D> path = navMesh.FindPath(start, end);
			Expect(IsSame(start, end) || IsWalkable(navMesh, start, end, path), "forest path is walkable");
			cornerCount += path.size() - 1;
			maxCornerCount = std::max(maxCornerCount, path.size() - 1);
			SCoord2D position = start;
			for (const SCoord2D target : path)
			{
				// 한 구간 위에 서버와 클라이언트가 있다. 클라이언트가 ProjectPoint로 옮긴 자리를 알려도 서버가 갈 수 있어야 한다.
				for (std::int32_t sample = 0; sample < 100; ++sample)
				{
					const double serverRatio = unit(random);
					const double clientRatio = std::min(1.0, serverRatio + unit(random) * 150.0 / GetDistance(position, target));
					const SCoord2D server = GameCoreLib::Geometry::Lerp(position, target, serverRatio);
					const SCoord2D client = navMesh.ProjectPoint(GameCoreLib::Geometry::Lerp(position, target, clientRatio));
					if (navMesh.Raycast(navMesh.ProjectPoint(server), client))
					{
						++grazeCount;
						Expect(navMesh.CanWalkStraight(server, client), "a point on the same segment is reachable");
					}
				}

				GameCoreLib::Movement::CMovementComponent movement;
				movement.SetDestination(target);
				while (const auto next = movement.Update(position, 450.0, 0.05))
				{
					position = *next;
					movement.OnPositionCommitted(position);
					const double projectedCm = GetDistance(position, navMesh.ProjectPoint(position));
					maxProjectedCm = std::max(maxProjectedCm, projectedCm);
					if (index < 200)
					{
						Expect(GetDistanceToForest(polygons, position) < 1e-6, "walking stays on the forest");
					}
				}
			}
		}
		std::printf("forest paths: %zu, corners per path %.2f (max %zu), walking position to ProjectPoint max %.3f cm\n", points.size() - 1,
			static_cast<double>(cornerCount) / static_cast<double>(points.size() - 1), maxCornerCount, maxProjectedCm);
		std::printf("forest segments blocked only by rounding: %zu\n", grazeCount);

		// 3. 폴리곤의 모서리마다 안쪽으로 조금씩 들어간 점과 변 위의 점에서도 잰다. 뾰족한 모서리가 가장 멀다.
		double maxCornerCm = 0.0;
		for (const SNavPolygon& polygon : polygons)
		{
			for (std::size_t index = 0; index < polygon.m_vertices.size(); ++index)
			{
				const SIntCoord2D a = polygon.m_vertices[index];
				const SIntCoord2D b = polygon.m_vertices[(index + 1) % polygon.m_vertices.size()];
				const SIntCoord2D c = polygon.m_vertices[(index + 2) % polygon.m_vertices.size()];
				for (std::int32_t sample = 0; sample < 200; ++sample)
				{
					// b에서 두 변을 따라 조금씩(최대 10 cm) 들어간 점이다. 가중치 하나가 0이면 변 위의 점이다.
					const double reachCm = 10.0 * unit(random);
					const double share = sample % 4 == 0 ? 0.0 : unit(random);
					const double toA = reachCm * share / std::hypot(a.m_xCm - b.m_xCm, a.m_yCm - b.m_yCm);
					const double toC = reachCm * (1.0 - share) / std::hypot(c.m_xCm - b.m_xCm, c.m_yCm - b.m_yCm);
					const SCoord2D point{b.m_xCm + (a.m_xCm - b.m_xCm) * toA + (c.m_xCm - b.m_xCm) * toC,
						b.m_yCm + (a.m_yCm - b.m_yCm) * toA + (c.m_yCm - b.m_yCm) * toC};
					maxCornerCm = std::max(maxCornerCm, GetDistance(point, navMesh.ProjectPoint(point)));
				}
			}
		}
		std::printf("forest corners: point to ProjectPoint max %.3f cm\n", maxCornerCm);
		Expect(std::max(maxProjectedCm, maxCornerCm) <= GameCoreLib::Navigation::kMaxProjectionCm, "ProjectPoint stays within the limit");

		// 4. 걸리는 시간. 두 점의 직선거리가 10 m 이내인 쌍과 100 m 이내인 쌍을 따로 잰다.
		for (const double rangeCm : {1000.0, 10000.0})
		{
			std::vector<std::pair<SCoord2D, SCoord2D>> pairs;
			while (pairs.size() < 2000)
			{
				const SCoord2D start = navMesh.ProjectPoint({anywhere(random), anywhere(random)});
				const SCoord2D end = navMesh.ProjectPoint({start.m_xCm + (unit(random) * 2.0 - 1.0) * rangeCm,
					start.m_yCm + (unit(random) * 2.0 - 1.0) * rangeCm});
				if (GetDistance(start, end) <= rangeCm)
				{
					pairs.emplace_back(start, end);
				}
			}
			std::size_t blockedCount = 0;
			const auto raycastStart = std::chrono::steady_clock::now();
			for (const auto& [start, end] : pairs)
			{
				blockedCount += navMesh.Raycast(start, end) ? 1 : 0;
			}
			const auto pathStart = std::chrono::steady_clock::now();
			std::size_t pointCount = 0;
			for (const auto& [start, end] : pairs)
			{
				pointCount += navMesh.FindPath(start, end).size();
			}
			const auto pathEnd = std::chrono::steady_clock::now();
			std::printf("within %.0f m: raycast %.2f us (blocked %zu of %zu), path %.1f us, points %zu\n", rangeCm / 100.0,
				std::chrono::duration<double, std::micro>(pathStart - raycastStart).count() / static_cast<double>(pairs.size()),
				blockedCount, pairs.size(),
				std::chrono::duration<double, std::micro>(pathEnd - pathStart).count() / static_cast<double>(pairs.size()),
				pointCount);
		}
	}
}

int main(void)
{
	std::filesystem::create_directories(kTestDirectory);
	CheckLoad();
	CheckStraight();
	CheckOneObstacle();
	CheckRaycastHit();
	CheckRing();
	CheckPocket();
	CheckProjectPoint();
	CheckWalkStraight();
	CheckForest();
	if (g_failures == 0)
	{
		std::printf("PASS: navmesh\n");
	}
	return g_failures == 0 ? 0 : 1;
}
