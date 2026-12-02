#include "MHLib/MHLibPch.h"
#include <array>
#include <cstdio>
#include <cmath>
#include <limits>
#include <algorithm>
#include <memory>
#include <functional>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <optional>
#include <cstdint>
#include "IContents.h"
#include "Types.h"
#include "SCoord2D.h"
#include "Server/GameDataAll.g.h"
#include "CSectorGrid.h"

#define CHECK(...) do { if (!(__VA_ARGS__)) { std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #__VA_ARGS__); return 1; } } while (false)

int main(void)
{
	using namespace GameServer;
	using namespace GameData::Server::World;
	const SMapRow map{.m_minXCm = -20, .m_minYCm = -10, .m_maxXCm = 20, .m_maxYCm = 15, .m_sectorSizeCm = 10};
	const CSectorGrid grid(SMapSectorLayout::FromRow(map));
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
	constexpr auto low = std::numeric_limits<int32>::min();
	constexpr auto high = std::numeric_limits<int32>::max();
	const SMapRow wide{.m_minXCm = low, .m_minYCm = low, .m_maxXCm = high, .m_maxYCm = high, .m_sectorSizeCm = std::numeric_limits<uint32>::max()};
	CHECK(CSectorGrid(SMapSectorLayout::FromRow(wide)).FindCell({high, high}) == SSectorCell{0, 0});
	std::puts("PASS: sector grid geometry");
}
