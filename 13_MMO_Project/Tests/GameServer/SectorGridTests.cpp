#include "pch.h"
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
	};

	CCharacterPtr MakeCharacter(uint64 playerId)
	{
		return std::make_shared<CCharacter>(static_cast<PlayerId>(playerId), std::make_unique<Database::GameDB::Player::SDbCharacter>());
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

		// 반경 0은 자기 섹터만, 반경 4는 이 격자 전체다.
		CSectorGrid selfOnly(layout, 0);
		CHECK(selfOnly.EnterObject(spFirst, {0, 0}));
		CHECK(IsActiveOnlyIn(selfOnly, 4, 3, {2, 1}, {2, 1}));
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
	CHECK(grid.FindCell({-20, -10}) == SSectorCell{0, 0});
	CHECK(grid.FindCell({20, 15}) == SSectorCell{3, 2});
	CHECK(grid.FindCell({-10, 0}) == SSectorCell{1, 1});
	CHECK(grid.FindCell({-10.25, -0.25}) == SSectorCell{0, 0});
	CHECK(grid.FindCell({std::nextafter(0.0, -1.0), 0}) == SSectorCell{1, 1});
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
	CHECK(CSectorGrid(SMapSectorLayout::FromRow(wide), 4).FindCell({high, high}) == SSectorCell{0, 0});
	if (CheckMembership() != 0)
	{
		return 1;
	}
	std::puts("PASS: sector grid geometry, membership, viewer counts");
}
