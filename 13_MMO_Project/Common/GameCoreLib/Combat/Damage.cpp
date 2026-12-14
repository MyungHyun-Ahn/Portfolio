#include "GameCoreLibPch.h"
#include <algorithm>
#include <limits>
#include "Combat/Damage.h"

namespace GameCoreLib::Combat
{
	std::uint32_t CalculateDamage(std::uint32_t attack, std::uint32_t damagePercent, std::uint32_t defense) noexcept
	{
		// 두 uint32의 곱은 uint64에 들어간다.
		const std::uint64_t scaled = static_cast<std::uint64_t>(attack) * damagePercent / 100;
		if (scaled <= defense)
		{
			return 1;
		}
		
		return static_cast<std::uint32_t>(std::min<std::uint64_t>(scaled - defense, std::numeric_limits<std::uint32_t>::max()));
	}
}
