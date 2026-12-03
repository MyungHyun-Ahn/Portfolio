#include "pch.h"
#include "IncludePacketAll.g.h"
#include "GameDataEnums.h"
#include "IncludeDbAll.h"
#include "Server/GameDataAll.g.h"
#include "CObject.h"
#include "CCharacter.h"
#include "CSector.h"
#include "CSectorGrid.h"

#define CHECK(...) do { if (!(__VA_ARGS__)) { std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #__VA_ARGS__); return 1; } } while (false)

namespace
{
	using namespace GameServer;

	// 플레이어가 아닌 객체. 수신자 명단과 조회자 수에 들어가지 않아야 한다.
	class CTestProp final : public CObject
	{
	public:
		CTestProp() noexcept
			: CObject(static_cast<GameData::EObjectType>(0), {})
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
		return std::make_shared<CCharacter>(static_cast<PlayerId>(playerId), std::make_unique<Database::GameDB::Player::SDbCharacter>());
	}

	bool IsCell(const std::optional<SSectorCell> &cell, uint32 x, uint32 y)
	{
		return cell && cell->m_x == x && cell->m_y == y;
	}

	// 주어진 섹터 번호 범위(양 끝 포함) 안의 섹터만 활성인지 확인한다.
	bool IsActiveOnlyIn(const CSectorGrid &grid, uint32 columns, uint32 rows, SSectorCell min, SSectorCell max)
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

	bool IsEmpty(const CSectorGrid &grid, uint32 columns, uint32 rows)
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

	std::unordered_set<NetEntityId> ObjectsInView(const CSectorGrid &grid, SSectorCell center)
	{
		std::unordered_set<NetEntityId> result;
		grid.ForEachObjectInView(center, [&result](const CObject &object) { result.insert(object.GetNetEntityId()); });
		return result;
	}

	PlayerIdUSet PlayersInView(const CSectorGrid &grid, SSectorCell center)
	{
		PlayerIdUSet result;
		grid.ForEachPlayerInView(center, [&result](PlayerId playerId) { result.insert(playerId); });
		return result;
	}

	int CheckMembership()
	{
		using namespace GameData::Server::World;
		// 4열 3행 격자, 한 변 10 cm.
		const auto layout = SMapSectorLayout::FromRow(
			SMapRow{.m_minXCm = -20, .m_minYCm = -10, .m_maxXCm = 20, .m_maxYCm = 15, .m_sectorSizeCm = 10});
		CSectorGrid grid(layout, 1);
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
		CSectorGrid selfOnly(layout, 0);
		CHECK(selfOnly.EnterObject(spFirst, {0, 0}));
		CHECK(IsActiveOnlyIn(selfOnly, 4, 3, {2, 1}, {2, 1}));
		CHECK(PlayersInView(selfOnly, {2, 1}) == PlayerIdUSet{static_cast<PlayerId>(1)});
		CHECK(PlayersInView(selfOnly, {1, 1}).empty() && ObjectsInView(selfOnly, {3, 1}).empty());
		CHECK(selfOnly.LeaveObject(spFirst->GetNetEntityId()));
		CHECK(IsEmpty(selfOnly, 4, 3));
		CSectorGrid wide(layout, 4);
		CHECK(wide.EnterObject(spFirst, {0, 0}));
		CHECK(IsActiveOnlyIn(wide, 4, 3, {0, 0}, {3, 2}));
		CHECK(wide.LeaveObject(spFirst->GetNetEntityId()));
		CHECK(IsEmpty(wide, 4, 3));
		return 0;
	}
}

int main(void)
{
	using namespace GameServer;
	using namespace GameData::Server::World;
	const SMapRow map{.m_minXCm = -20, .m_minYCm = -10, .m_maxXCm = 20, .m_maxYCm = 15, .m_sectorSizeCm = 10};
	const CSectorGrid grid(SMapSectorLayout::FromRow(map), 1);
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
	CHECK(IsCell(CSectorGrid(SMapSectorLayout::FromRow(wide), 4).FindCell({high, high}), 0, 0));
	if (CheckMembership() != 0)
	{
		return 1;
	}
	std::puts("PASS: sector grid geometry, membership, viewer counts, view queries");
}
