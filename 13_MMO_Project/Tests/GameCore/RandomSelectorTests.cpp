#include "GameCoreLibPch.h"
#include <array>
#include <cstdio>

namespace
{
	constexpr int kDrawCount = 100000;
	int g_failures = 0;

	// 0번부터 차례로 weights의 가중치로 등록하고 kDrawCount번 뽑아 나온 비율을 비교한다.
	// 허용 오차 1.5 %p는 10만 번 뽑을 때 비율의 표준편차(최대 0.16 %p)의 9배가 넘는다. 구현이 맞으면 실패하지 않는다.
	template<std::size_t kCount>
	void ExpectRatios(const std::array<std::uint32_t, kCount> &weights, const std::array<double, kCount> &percents, const char *pName)
	{
		GameCoreLib::Math::CRandomSelector<std::size_t> selector;
		for (std::size_t index = 0; index < kCount; ++index)
		{
			selector.RegisterKey(index, weights[index]);
		}

		std::array<int, kCount> counts{};
		for (int draw = 0; draw < kDrawCount; ++draw)
		{
			++counts[selector.SelectKey()];
		}

		for (std::size_t index = 0; index < kCount; ++index)
		{
			const double percent = 100.0 * counts[index] / kDrawCount;
			// 0 %와 100 %는 오차가 없어야 한다.
			const double tolerance = percents[index] == 0.0 || percents[index] == 100.0 ? 0.0 : 1.5;
			if (std::abs(percent - percents[index]) > tolerance)
			{
				std::printf("FAIL: %s, key %zu should be %.1f %%, got %.2f %%\n", pName, index, percents[index], percent);
				++g_failures;
			}
		}
	}
}

int main()
{
	ExpectRatios<1>({100}, {100.0}, "one key");
	ExpectRatios<2>({70, 30}, {70.0, 30.0}, "bite and claw");
	// 가장 작은 가중치에서는 구간의 끝을 하나만 잘못 잡아도 비율이 크게 달라진다.
	ExpectRatios<3>({1, 1, 1}, {33.3, 33.3, 33.3}, "smallest weights");
	ExpectRatios<3>({1, 2, 5}, {12.5, 25.0, 62.5}, "sum other than 100");
	ExpectRatios<4>({0, 1, 0, 1}, {0.0, 50.0, 0.0, 50.0}, "zero weight before and between");
	ExpectRatios<2>({1, 0}, {100.0, 0.0}, "zero weight at the end");

	if (g_failures != 0)
	{
		return 1;
	}
	std::printf("PASS: random selector\n");
	return 0;
}
