#include "GameCoreLibPch.h"
#include <cstdio>
#include <limits>

namespace
{
	int g_failures = 0;

	void Expect(std::uint32_t expected, std::uint32_t attack, std::uint32_t damagePercent, std::uint32_t defense, const char *pName)
	{
		const std::uint32_t actual = GameCoreLib::Combat::CalculateDamage(attack, damagePercent, defense);
		if (expected != actual)
		{
			std::printf("FAIL: %s should be %u, got %u\n", pName, expected, actual);
			++g_failures;
		}
	}
}

int main()
{
	constexpr std::uint32_t kMax = std::numeric_limits<std::uint32_t>::max();

	// 지금 표의 값이다. 캐릭터 공격력 10, 하이에나 방어력 2, 우두머리 방어력 4.
	Expect(8, 10, 100, 2, "slash on a hyena");
	Expect(6, 10, 100, 4, "slash on an alpha hyena");
	Expect(6, 10, 80, 2, "sweep on a hyena");
	Expect(10, 10, 120, 2, "pierce on a hyena");
	Expect(13, 10, 150, 2, "fireball on a hyena");
	Expect(1, 10, 30, 2, "fire pillar tick on a hyena");

	// 방어력이 피해와 같거나 더 커도 1은 들어간다.
	Expect(1, 10, 100, 10, "defense equal to the scaled attack");
	Expect(1, 10, 100, 11, "defense above the scaled attack");
	Expect(1, 10, 100, kMax, "largest defense");
	Expect(1, 0, 100, 0, "no attack");
	Expect(1, 10, 0, 0, "no percent");
	Expect(2, 12, 100, 10, "one above the floor");

	// 나눗셈은 버린다. 7 × 150 / 100 = 10.5 -> 10, 199 / 100 = 1.99 -> 1
	Expect(10, 7, 150, 0, "half is dropped");
	Expect(1, 1, 199, 0, "almost two is one");
	Expect(2, 1, 200, 0, "exactly two");

	// 곱이 uint32를 넘어도 계산이 틀어지지 않고, 결과가 uint32를 넘으면 최댓값이다.
	Expect(3000000000u, 3000000000u, 100, 0, "attack above int32");
	Expect(kMax, kMax, 200, 0, "result above uint32");
	Expect(kMax, kMax, kMax, 0, "largest product");
	Expect(kMax - 5, kMax, 100, 5, "largest attack minus defense");

	if (g_failures != 0)
	{
		std::printf("%d failure(s)\n", g_failures);
		return 1;
	}
	std::printf("PASS: damage formula with the table values, floor of 1, truncation, large values\n");
	return 0;
}
