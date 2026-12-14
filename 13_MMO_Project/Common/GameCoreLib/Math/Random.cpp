#include "GameCoreLibPch.h"
#include <random>
#include "Math/Random.h"

namespace GameCoreLib::Math
{
	namespace
	{
		std::mt19937 &getThreadEngine()
		{
			thread_local std::mt19937 engine{std::random_device{}()};
			return engine;
		}
	}

	std::int32_t RandomInt(std::int32_t min, std::int32_t max)
	{
		return std::uniform_int_distribution<std::int32_t>(min, max)(getThreadEngine());
	}

	double RandomDouble(double min, double max)
	{
		return std::uniform_real_distribution<double>(min, max)(getThreadEngine());
	}
}
