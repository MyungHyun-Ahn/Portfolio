#include "pch.h"
#include "IncludePacketAll.g.h"
#include "GameDataEnums.h"
#include "IncludeDbAll.h"
#include "Server/GameDataAll.g.h"
#include "Config/SWorldSettings.h"
#include "Config/SProfileSettings.h"
#include "Config/SGameServerConfig.h"
#include "Session/CPlayerSessionRegistry.h"
#include "Object/CObject.h"
#include "Skill/CSkillManager.h"
#include "Object/CUnit.h"
#include "Object/Character/CCharacter.h"
#include "Map/CListPacketManager.h"
#include "Map/Sector/CSector.h"
#include "Map/Sector/CSectorGrid.h"
#include "Contents/CPlayerContents.h"
#include "Map/CMap.h"
#include "Map/CMapManager.h"
#include "CGameServer.h"

#define CHECK(...) do { if (!(__VA_ARGS__)) { std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #__VA_ARGS__); return 1; } } while (false)

namespace
{
	using namespace GameServer;

	// 빌드가 실행 파일 옆에 복사한 서버 게임 데이터를 읽는다.
	std::unique_ptr<GameData::Server::CGameDataTables> LoadGameData()
	{
		std::wstring path(MAX_PATH, wchar_t{});
		path.resize(GetModuleFileNameW(nullptr, path.data(), MAX_PATH));
		return GameData::Server::CGameDataTables::Load(std::filesystem::path(path).parent_path() / "Data" / "Server");
	}

	// 플레이어가 아닌 객체. 수신자 명단과 조회자 수에 들어가지 않아야 한다.
	class CTestProp final : public Object::CObject
	{
	public:
		CTestProp() noexcept
			: Object::CObject(static_cast<GameData::EObjectType>(0), {})
		{
		}

		Game::SObjectDataUPtr MakeSpawnData() const override
		{
			return nullptr;
		}

	private:
		double getMoveSpeedCmPerSecond() const noexcept override
		{
			return 0.0;
		}
	};

	CCharacterPtr MakeCharacter(uint64 playerId)
	{
		return std::make_shared<Object::Character::CCharacter>(static_cast<PlayerId>(playerId), std::make_unique<Database::GameDB::Player::SDbCharacter>());
	}

	bool IsCell(const std::optional<Map::Sector::SSectorCell> &cell, uint32 x, uint32 y)
	{
		return cell && cell->m_x == x && cell->m_y == y;
	}

	// 주어진 섹터 번호 범위(양 끝 포함) 안의 섹터만 활성인지 확인한다.
	bool IsActiveOnlyIn(const Map::Sector::CSectorGrid &grid, uint32 columns, uint32 rows, Map::Sector::SSectorCell min, Map::Sector::SSectorCell max)
	{
		for (uint32 y = 0; y < rows; ++y)
		{
			for (uint32 x = 0; x < columns; ++x)
			{
				const bool isInside = min.m_x <= x && x <= max.m_x && min.m_y <= y && y <= max.m_y;
				if (grid.GetSector({x, y}).IsActive() != isInside)
				{
					return false;
				}
			}
		}
		return true;
	}

	bool IsEmpty(const Map::Sector::CSectorGrid &grid, uint32 columns, uint32 rows)
	{
		for (uint32 y = 0; y < rows; ++y)
		{
			for (uint32 x = 0; x < columns; ++x)
			{
				const auto &sector = grid.GetSector({x, y});
				if (sector.IsActive() || !sector.GetObjects().empty() || !sector.GetPlayerIds().empty())
				{
					return false;
				}
			}
		}
		return true;
	}

	std::unordered_set<NetEntityId> ObjectsInView(const Map::Sector::CSectorGrid &grid, Map::Sector::SSectorCell center)
	{
		std::unordered_set<NetEntityId> result;
		grid.ForEachObjectInView(center, [&result](const Object::CObject &object)
		{
			result.insert(object.GetNetEntityId());
			return true;
		});
		return result;
	}

	PlayerIdUSet PlayersInView(const Map::Sector::CSectorGrid &grid, Map::Sector::SSectorCell center)
	{
		PlayerIdUSet result;
		grid.ForEachPlayerInView(center, [&result](PlayerId playerId) { result.insert(playerId); });
		return result;
	}

	// 활성 섹터의 객체를 방문한 순서대로 모은다. 같은 객체를 두 번 방문하면 두 번 들어간다.
	NetEntityIdVec ActiveObjects(const Map::Sector::CSectorGrid &grid)
	{
		NetEntityIdVec result;
		grid.ForEachActiveObject([&result](Object::CObject &object)
			{
				result.push_back(object.GetNetEntityId());
			});
		std::sort(result.begin(), result.end());
		return result;
	}

	int CheckActiveObjects(Map::CMap &ownerMap)
	{
		using namespace GameData::Server::World;
		// 4열 3행 격자, 한 변 10 cm.
		const auto layout = SMapSectorLayout::FromRow(
			SMapRow{.m_minXCm = -20, .m_minYCm = -10, .m_maxXCm = 20, .m_maxYCm = 15, .m_sectorSizeCm = 10});
		Map::Sector::CSectorGrid grid(ownerMap, layout, 1);
		const auto spNear = std::make_shared<CTestProp>();
		const auto spFar = std::make_shared<CTestProp>();
		CHECK(grid.EnterObject(spNear, {-5, 5}));	// (1, 1)
		CHECK(grid.EnterObject(spFar, {15, 12}));	// (3, 2)

		// 보는 플레이어가 없으면 아무 객체도 방문하지 않는다.
		CHECK(ActiveObjects(grid).empty());

		// 모서리 (0, 0)의 플레이어는 (1, 1)까지 본다. 두 플레이어가 함께 보는 섹터의 객체도 한 번만 방문한다. ID는 만든 순서로 커진다.
		const auto spFirst = MakeCharacter(1);
		const auto spSecond = MakeCharacter(2);
		CHECK(grid.EnterObject(spFirst, {-20, -10}));
		CHECK(grid.EnterObject(spSecond, {-20, -10}));
		CHECK(ActiveObjects(grid) == NetEntityIdVec{spNear->GetNetEntityId(), spFirst->GetNetEntityId(), spSecond->GetNetEntityId()});

		// 플레이어가 (3, 2)로 옮기면 그 주변의 객체만 방문한다.
		CHECK(grid.LeaveObject(spFirst->GetNetEntityId()));
		grid.MoveObject(spSecond->GetNetEntityId(), {3, 2});
		CHECK(ActiveObjects(grid) == NetEntityIdVec{spFar->GetNetEntityId(), spSecond->GetNetEntityId()});

		CHECK(grid.LeaveObject(spSecond->GetNetEntityId()));
		CHECK(ActiveObjects(grid).empty());
		return 0;
	}

	int CheckMembership(Map::CMap &ownerMap)
	{
		using namespace GameData::Server::World;
		// 4열 3행 격자, 한 변 10 cm.
		const auto layout = SMapSectorLayout::FromRow(
			SMapRow{.m_minXCm = -20, .m_minYCm = -10, .m_maxXCm = 20, .m_maxYCm = 15, .m_sectorSizeCm = 10});
		Map::Sector::CSectorGrid grid(ownerMap, layout, 1);
		const auto spFirst = MakeCharacter(1);
		const auto spSecond = MakeCharacter(2);

		// 모서리 (0, 0): 조회 범위가 맵 안쪽 네 칸으로 잘린다.
		CHECK(grid.EnterObject(spFirst, {-20, -10}));
		CHECK(grid.GetSector({0, 0}).GetObjects().count(spFirst->GetNetEntityId()) == 1);
		CHECK(grid.GetSector({0, 0}).GetPlayerIds().count(static_cast<PlayerId>(1)) == 1);
		CHECK(IsActiveOnlyIn(grid, 4, 3, {0, 0}, {1, 1}));

		// 맵 밖 좌표와 빈 포인터는 등록되지 않고 기존 상태를 바꾸지 않는다.
		CHECK(!grid.EnterObject(MakeCharacter(9), {100, 0}));
		CHECK(!grid.EnterObject(CObjectPtr{}, {0, 0}));
		CHECK(IsActiveOnlyIn(grid, 4, 3, {0, 0}, {1, 1}));

		// 중앙 (2, 1): 아홉 칸. 첫 플레이어의 범위와 (1, 0), (1, 1)에서 겹친다.
		CHECK(grid.EnterObject(spSecond, {0, 0}));
		CHECK(grid.GetSector({2, 1}).GetPlayerIds().count(static_cast<PlayerId>(2)) == 1);

		// 첫 플레이어가 나가도 겹친 칸은 둘째 플레이어 때문에 활성으로 남는다.
		CHECK(grid.LeaveObject(spFirst->GetNetEntityId()));
		CHECK(IsActiveOnlyIn(grid, 4, 3, {1, 0}, {3, 2}));
		CHECK(grid.GetSector({0, 0}).GetObjects().empty() && grid.GetSector({0, 0}).GetPlayerIds().empty());
		// 섹터에 남은 참조가 없다.
		CHECK(spFirst.use_count() == 1);
		CHECK(!grid.LeaveObject(spFirst->GetNetEntityId()));

		CHECK(grid.LeaveObject(spSecond->GetNetEntityId()));
		CHECK(IsEmpty(grid, 4, 3));

		// 반대쪽 모서리 (3, 2)와 변 (0, 1).
		CHECK(grid.EnterObject(spFirst, {20, 15}));
		CHECK(IsActiveOnlyIn(grid, 4, 3, {2, 1}, {3, 2}));
		CHECK(grid.LeaveObject(spFirst->GetNetEntityId()));
		CHECK(grid.EnterObject(spFirst, {-20, 0}));
		CHECK(IsActiveOnlyIn(grid, 4, 3, {0, 0}, {1, 2}));
		CHECK(grid.LeaveObject(spFirst->GetNetEntityId()));
		CHECK(IsEmpty(grid, 4, 3));

		// 플레이어가 아닌 객체는 객체 명단에만 들어가고 섹터를 활성으로 만들지 않는다.
		const auto spProp = std::make_shared<CTestProp>();
		CHECK(grid.EnterObject(spProp, {0, 0}));
		CHECK(grid.GetSector({2, 1}).GetObjects().count(spProp->GetNetEntityId()) == 1);
		CHECK(grid.GetSector({2, 1}).GetPlayerIds().empty());
		CHECK(!grid.GetSector({2, 1}).IsActive());
		CHECK(grid.LeaveObject(spProp->GetNetEntityId()));
		CHECK(IsEmpty(grid, 4, 3));

		// 주변 조회: 중심 섹터의 조회 범위 안에 등록된 객체와 플레이어만 방문한다. 중심 섹터 자신도 포함한다.
		// 첫 플레이어 (0, 0), 둘째 플레이어 (2, 1), 플레이어가 아닌 객체 (1, 1).
		CHECK(grid.EnterObject(spFirst, {-20, -10}));
		CHECK(grid.EnterObject(spSecond, {0, 0}));
		CHECK(grid.EnterObject(spProp, {-5, 5}));
		const auto first = spFirst->GetNetEntityId();
		const auto second = spSecond->GetNetEntityId();
		const auto prop = spProp->GetNetEntityId();
		// 모서리 (0, 0)의 범위는 (0..1, 0..1)이다.
		CHECK(ObjectsInView(grid, {0, 0}) == std::unordered_set<NetEntityId>{first, prop});
		CHECK(PlayersInView(grid, {0, 0}) == PlayerIdUSet{static_cast<PlayerId>(1)});
		// (1, 1)의 범위는 (0..2, 0..2)라 셋 모두 보인다. 객체는 수신자 명단에 없다.
		CHECK(ObjectsInView(grid, {1, 1}) == std::unordered_set<NetEntityId>{first, second, prop});
		CHECK(PlayersInView(grid, {1, 1}) == PlayerIdUSet{static_cast<PlayerId>(1), static_cast<PlayerId>(2)});
		// visit이 false를 돌려주면 남은 객체를 돌지 않는다. 섹터가 달라도 바로 멈춘다.
		size_t visitCount = 0;
		grid.ForEachObjectInView({1, 1}, [&visitCount](const Object::CObject &)
		{
			++visitCount;
			return false;
		});
		CHECK(visitCount == 1);
		// 반대쪽 모서리 (3, 2)의 범위는 (2..3, 1..2)다.
		CHECK(ObjectsInView(grid, {3, 2}) == std::unordered_set<NetEntityId>{second});
		CHECK(PlayersInView(grid, {3, 2}) == PlayerIdUSet{static_cast<PlayerId>(2)});
		// 조회는 명단과 조회자 수를 바꾸지 않는다.
		// 활성 섹터는 두 플레이어의 범위 (0..1, 0..1)과 (1..3, 0..2)의 합이다. (0, 2)만 어느 범위에도 없다.
		CHECK(grid.GetSector({0, 0}).IsActive() && grid.GetSector({3, 2}).IsActive() && !grid.GetSector({0, 2}).IsActive());
		// 제거는 객체가 있던 섹터를 돌려준다. 인계 뒤처럼 좌표를 읽을 수 없을 때 주변을 찾는 데 쓴다.
		CHECK(IsCell(grid.LeaveObject(first), 0, 0) && IsCell(grid.LeaveObject(second), 2, 1) && IsCell(grid.LeaveObject(prop), 1, 1));
		CHECK(ObjectsInView(grid, {1, 1}).empty() && PlayersInView(grid, {1, 1}).empty());
		CHECK(IsEmpty(grid, 4, 3));

		// 반경 0은 자기 섹터만, 반경 4는 이 격자 전체다.
		Map::Sector::CSectorGrid selfOnly(ownerMap, layout, 0);
		CHECK(selfOnly.EnterObject(spFirst, {0, 0}));
		CHECK(IsActiveOnlyIn(selfOnly, 4, 3, {2, 1}, {2, 1}));
		CHECK(PlayersInView(selfOnly, {2, 1}) == PlayerIdUSet{static_cast<PlayerId>(1)});
		CHECK(PlayersInView(selfOnly, {1, 1}).empty() && ObjectsInView(selfOnly, {3, 1}).empty());
		CHECK(selfOnly.LeaveObject(spFirst->GetNetEntityId()));
		CHECK(IsEmpty(selfOnly, 4, 3));
		Map::Sector::CSectorGrid wide(ownerMap, layout, 4);
		CHECK(wide.EnterObject(spFirst, {0, 0}));
		CHECK(IsActiveOnlyIn(wide, 4, 3, {0, 0}, {3, 2}));
		CHECK(wide.LeaveObject(spFirst->GetNetEntityId()));
		CHECK(IsEmpty(wide, 4, 3));
		return 0;
	}

	GameCoreLib::Geometry::SCoord2D CellCenter(uint32 x, uint32 y)
	{
		return {x * 10 + 5.0, y * 10 + 5.0};
	}

	// 섹터 번호(y * 5 + x)별 방문 횟수. 5열 격자에서 쓴다.
	using CellVisitCounts = std::unordered_map<uint32, uint32>;

	CellVisitCounts VisitOnce(std::initializer_list<Map::Sector::SSectorCell> cells)
	{
		CellVisitCounts result;
		for (const auto cell : cells)
		{
			result[cell.m_y * 5 + cell.m_x] = 1;
		}
		return result;
	}

	int CheckSectorMove(Map::CMap &ownerMap)
	{
		using namespace GameData::Server::World;
		// 5열 5행 격자, 한 변 10 cm, 반경 1.
		const auto layout = SMapSectorLayout::FromRow(SMapRow{.m_maxXCm = 50, .m_maxYCm = 50, .m_sectorSizeCm = 10});
		Map::Sector::CSectorGrid grid(ownerMap, layout, 1);
		CHECK(IsCell(grid.FindCell(CellCenter(4, 4)), 4, 4) && IsCell(grid.FindCell({50, 50}), 4, 4));
		const auto spPlayer = MakeCharacter(1);
		const auto player = spPlayer->GetNetEntityId();

		// 가로 이동: 명단이 새 섹터로 옮겨지고, 활성 섹터는 새 범위뿐이다.
		CHECK(grid.EnterObject(spPlayer, CellCenter(1, 1)));
		grid.MoveObject(player, {2, 1});
		CHECK(grid.GetSector({1, 1}).GetObjects().empty() && grid.GetSector({1, 1}).GetPlayerIds().empty());
		CHECK(grid.GetSector({2, 1}).GetObjects().count(player) == 1);
		CHECK(grid.GetSector({2, 1}).GetPlayerIds().count(static_cast<PlayerId>(1)) == 1);
		CHECK(IsActiveOnlyIn(grid, 5, 5, {1, 0}, {3, 2}));
		// 대각선 이동도 한 번에 옮긴다.
		grid.MoveObject(player, {3, 2});
		CHECK(IsActiveOnlyIn(grid, 5, 5, {2, 1}, {4, 3}));
		// 기억한 섹터도 바뀌어, 제거는 마지막으로 옮긴 섹터를 돌려주고 조회자 수를 모두 되돌린다.
		CHECK(IsCell(grid.LeaveObject(player), 3, 2));
		CHECK(spPlayer.use_count() == 1);
		CHECK(IsEmpty(grid, 5, 5));

		// 플레이어가 아닌 객체를 옮겨도 조회자 수는 그대로다.
		const auto spProp = std::make_shared<CTestProp>();
		const auto prop = spProp->GetNetEntityId();
		CHECK(grid.EnterObject(spPlayer, CellCenter(0, 0)));
		CHECK(grid.EnterObject(spProp, CellCenter(4, 4)));
		grid.MoveObject(prop, {3, 3});
		CHECK(grid.GetSector({4, 4}).GetObjects().empty());
		CHECK(grid.GetSector({3, 3}).GetObjects().count(prop) == 1 && grid.GetSector({3, 3}).GetPlayerIds().empty());
		CHECK(IsActiveOnlyIn(grid, 5, 5, {0, 0}, {1, 1}));
		CHECK(grid.LeaveObject(player) && grid.LeaveObject(prop));
		CHECK(IsEmpty(grid, 5, 5));

		// 범위 차이: 섹터마다 객체를 하나씩 두고, 방문한 섹터와 횟수를 센다.
		std::vector<CObjectPtr> props;
		std::unordered_map<NetEntityId, uint32> cellsByEntity;
		for (uint32 y = 0; y < 5; ++y)
		{
			for (uint32 x = 0; x < 5; ++x)
			{
				const auto &spCellProp = props.emplace_back(std::make_shared<CTestProp>());
				CHECK(grid.EnterObject(spCellProp, CellCenter(x, y)));
				cellsByEntity.emplace(spCellProp->GetNetEntityId(), y * 5 + x);
			}
		}
		const auto visit = [&grid, &cellsByEntity](Map::Sector::SSectorCell center, Map::Sector::SSectorCell exceptCenter)
		{
			CellVisitCounts counts;
			grid.ForEachObjectInViewExcept(center, exceptCenter,
				[&counts, &cellsByEntity](const Object::CObject &object)
				{
					++counts[cellsByEntity.at(object.GetNetEntityId())];
					return true;
				});
			return counts;
		};
		// 가로 한 칸: 새로 보이는 열과 더 이상 보이지 않는 열. 인자를 바꾸면 반대쪽이다.
		CHECK(visit({2, 1}, {1, 1}) == VisitOnce({{3, 0}, {3, 1}, {3, 2}}));
		CHECK(visit({1, 1}, {2, 1}) == VisitOnce({{0, 0}, {0, 1}, {0, 2}}));
		// 대각선 한 칸: ㄱ자 다섯 섹터이고 모서리 (3, 3)도 한 번만 방문한다.
		CHECK(visit({2, 2}, {1, 1}) == VisitOnce({{3, 1}, {3, 2}, {3, 3}, {1, 3}, {2, 3}}));
		CHECK(visit({1, 1}, {2, 2}) == VisitOnce({{0, 0}, {1, 0}, {2, 0}, {0, 1}, {0, 2}}));
		// 같은 섹터는 차이가 없고, 범위가 겹치지 않을 만큼 멀면 범위 전체다.
		CHECK(visit({2, 2}, {2, 2}).empty());
		CHECK(visit({0, 0}, {4, 4}) == VisitOnce({{0, 0}, {1, 0}, {0, 1}, {1, 1}}));
		// 맵 가장자리에서 잘린 범위끼리도 맞게 비교한다.
		CHECK(visit({0, 0}, {1, 0}).empty());
		CHECK(visit({1, 0}, {0, 0}) == VisitOnce({{2, 0}, {2, 1}}));
		// 플레이어가 없으므로 활성 섹터도 없다.
		CHECK(!grid.GetSector({0, 0}).IsActive() && !grid.GetSector({4, 4}).IsActive());
		for (const auto &spCellProp : props)
		{
			CHECK(grid.LeaveObject(spCellProp->GetNetEntityId()));
		}
		CHECK(IsEmpty(grid, 5, 5));
		return 0;
	}

	std::unordered_set<NetEntityId> ObjectsInBounds(const Map::Sector::CSectorGrid &grid, GameCoreLib::Geometry::SCoord2D min,
		GameCoreLib::Geometry::SCoord2D max)
	{
		std::unordered_set<NetEntityId> result;
		grid.ForEachObjectInBounds(min, max, [&result](const Object::CObject &object)
		{
			result.insert(object.GetNetEntityId());
			return true;
		});
		return result;
	}

	int CheckBoundsQuery(Map::CMap &ownerMap)
	{
		using namespace GameData::Server::World;
		// 4열 3행 격자, 한 변 10 cm. 열 경계 x = -10, 0, 10, 행 경계 y = 0, 10.
		const auto layout = SMapSectorLayout::FromRow(
			SMapRow{.m_minXCm = -20, .m_minYCm = -10, .m_maxXCm = 20, .m_maxYCm = 15, .m_sectorSizeCm = 10});
		Map::Sector::CSectorGrid grid(ownerMap, layout, 1);
		const auto spCorner = std::make_shared<CTestProp>();
		const auto spLeft = std::make_shared<CTestProp>();
		const auto spRight = std::make_shared<CTestProp>();
		const auto spFar = std::make_shared<CTestProp>();
		const auto spBottomRight = std::make_shared<CTestProp>();
		CHECK(grid.EnterObject(spCorner, {-15, -5}));		// (0, 0)
		CHECK(grid.EnterObject(spLeft, {-5, 5}));			// (1, 1)
		CHECK(grid.EnterObject(spRight, {5, 5}));			// (2, 1)
		CHECK(grid.EnterObject(spFar, {15, 12}));			// (3, 2)
		CHECK(grid.EnterObject(spBottomRight, {15, -5}));	// (3, 0)
		const auto id = [](const std::shared_ptr<CTestProp> &spProp) { return spProp->GetNetEntityId(); };

		// 열 경계 x = 0과 행 경계 y = 0에 걸친 작은 사각형은 네 칸 (1~2, 0~1)을 돈다.
		CHECK(ObjectsInBounds(grid, {-1, -1}, {1, 1}) == std::unordered_set<NetEntityId>{id(spLeft), id(spRight)});
		// 한 칸 안의 사각형은 그 칸만 돈다.
		CHECK(ObjectsInBounds(grid, {11, 11}, {12, 12}) == std::unordered_set<NetEntityId>{id(spFar)});
		// 맵 밖으로 나간 부분은 자른다. 아래로 나간 사각형은 x 3열, y 0행만 돈다.
		CHECK(ObjectsInBounds(grid, {15, -100}, {500, -5}) == std::unordered_set<NetEntityId>{id(spBottomRight)});
		// 맵 전체를 덮으면 모두 돈다.
		CHECK(ObjectsInBounds(grid, {-1000, -1000}, {1000, 1000}).size() == 5);
		// 맵과 겹치지 않으면 아무것도 돌지 않는다. 맵 경계에 딱 닿으면 겹친다.
		CHECK(ObjectsInBounds(grid, {100, 100}, {200, 200}).empty());
		CHECK(ObjectsInBounds(grid, {-50, -50}, {-20.5, 50}).empty());
		CHECK(ObjectsInBounds(grid, {-50, -10}, {-20, -10}) == std::unordered_set<NetEntityId>{id(spCorner)});

		// visit이 false를 돌려주면 멈춘다.
		int visited = 0;
		grid.ForEachObjectInBounds({-1000, -1000}, {1000, 1000}, [&visited](const Object::CObject &)
		{
			++visited;
			return false;
		});
		CHECK(visited == 1);

		for (const auto &spProp : {spCorner, spLeft, spRight, spFar, spBottomRight})
		{
			CHECK(grid.LeaveObject(spProp->GetNetEntityId()));
		}
		CHECK(IsEmpty(grid, 4, 3));
		return 0;
	}
}

int main(void)
{
	using namespace GameServer;
	using namespace GameData::Server::World;

	// 격자의 섹터는 통지를 보낼 맵을 참조한다. 서버와 런타임은 만들기만 하고 시작하지 않는다.
	MHLib::utils::CLogger::GetInstance()->SetLogLevel(MHLib::utils::ELogLevel::Error);
	const auto upTables = LoadGameData();
	CHECK(upTables != nullptr);
	const std::chrono::milliseconds frameInterval{50};
	Config::SGameServerConfig config{};
	config.m_contents.m_workerCount = 1;
	config.m_contents.m_frameInterval = frameInterval;
	const auto upServer = std::make_unique<CGameServer>(config);
	ContentsRuntimeLib::CContentsRuntime runtime(1, frameInterval);
	Map::CMapManager mapManager(runtime, *upServer, 1, 1);
	const auto *pMapRow = CMapTable::Find(1);
	CHECK(pMapRow != nullptr);
	Map::CMap ownerMap(1, *pMapRow, *upServer, mapManager);

	const SMapRow map{.m_minXCm = -20, .m_minYCm = -10, .m_maxXCm = 20, .m_maxYCm = 15, .m_sectorSizeCm = 10};
	const Map::Sector::CSectorGrid grid(ownerMap, SMapSectorLayout::FromRow(map), 1);
	CHECK(IsCell(grid.FindCell({-20, -10}), 0, 0));
	CHECK(IsCell(grid.FindCell({20, 15}), 3, 2));
	CHECK(IsCell(grid.FindCell({-10, 0}), 1, 1));
	CHECK(IsCell(grid.FindCell({-10.25, -0.25}), 0, 0));
	CHECK(IsCell(grid.FindCell({std::nextafter(0.0, -1.0), 0}), 1, 1));
	CHECK(!grid.FindCell({20.01, 15}) && !grid.FindCell({-20.01, 0}));
	CHECK(!grid.FindCell({0, 15.01}) && !grid.FindCell({0, -10.01}));
	CHECK(!grid.FindCell({std::numeric_limits<double>::quiet_NaN(), 0}));
	const SMapRow square{.m_maxXCm = 64, .m_maxYCm = 64, .m_sectorSizeCm = 1};
	const auto squareLayout = SMapSectorLayout::FromRow(square);
	CHECK(squareLayout.IsValid());
	CHECK(!SMapSectorLayout::FromRow(SMapRow{.m_maxXCm = 4097, .m_maxYCm = 1, .m_sectorSizeCm = 1}).IsValid());
	CHECK(!SMapSectorLayout::FromRow(SMapRow{}).IsValid());
	constexpr auto low = (std::numeric_limits<int32>::min)();
	constexpr auto high = (std::numeric_limits<int32>::max)();
	const SMapRow wide{.m_minXCm = low, .m_minYCm = low, .m_maxXCm = high, .m_maxYCm = high, .m_sectorSizeCm = (std::numeric_limits<uint32>::max)()};
	CHECK(IsCell(Map::Sector::CSectorGrid(ownerMap, SMapSectorLayout::FromRow(wide), 4).FindCell({high, high}), 0, 0));
	if (CheckMembership(ownerMap) != 0 || CheckSectorMove(ownerMap) != 0 || CheckBoundsQuery(ownerMap) != 0 ||
		CheckActiveObjects(ownerMap) != 0)
	{
		return 1;
	}
	std::puts("PASS: sector grid geometry, membership, viewer counts, view queries, sector moves, view differences, "
		"bounds queries, active objects");
}
