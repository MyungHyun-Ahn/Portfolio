#pragma once

namespace GameServer
{
	// 플레이어 세션 등록부가 발급하는 런타임 식별자다. 네트워크 세션이나 영속 캐릭터 ID와 다른 타입이다.
	enum class PlayerId : std::uint64_t
	{
		Invalid = 0,
	};
}
