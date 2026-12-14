#pragma once

namespace GameCoreLib::Math
{
	// 게임 로직이 쓰는 난수다. 생성기는 스레드마다 하나이고 그 스레드에서 처음 부를 때 시드한다.
	// 호출한 스레드의 생성기만 쓰므로 락이 없고, 어느 스레드에서 불러도 된다. 같은 결과를 다시 만드는 시드 지정은 없다.

	// min 이상 max 이하의 정수를 고르게 뽑는다. min <= max여야 한다.
	[[nodiscard]]
	std::int32_t RandomInt(std::int32_t min, std::int32_t max);
	// min 이상 max 미만의 실수를 고르게 뽑는다. min < max여야 한다.
	[[nodiscard]]
	double RandomDouble(double min, double max);
}
