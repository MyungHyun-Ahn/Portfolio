#include <barrier>
#include <cassert>
#include <cstdint>
#include <memory>
#include <optional>
#include <shared_mutex>
#include <thread>
#include <unordered_map>
#include "IContents.h"
#include "Types.h"
#include "Session/CPlayerSessionRegistry.h"

#ifdef NDEBUG
#error PlayerSessionRegistryTests requires assertions to be enabled.
#endif

using ContentsRuntimeLib::ContentsInstanceId;
using GameServer::Session::CPlayerSessionRegistry;
using GameServer::PlayerId;

constexpr std::uint64_t kSessionId = 0xf123000000000001ULL;
constexpr ContentsInstanceId kHubId = 1;
constexpr ContentsInstanceId kMapId = 2;

void CheckRegistration()
{
	Session::CPlayerSessionRegistry sessions;
	static_assert(noexcept(sessions.RegisterSession(kSessionId, kHubId)));
	const auto first = sessions.RegisterSession(kSessionId, kHubId);
	assert(first != PlayerId::Invalid);
	assert(sessions.RegisterSession(kSessionId, kMapId) == first);
	assert(sessions.GetPlayerId(kSessionId) == first);
	assert(sessions.GetSessionId(first) == kSessionId);

	PlayerId removed;
	ContentsInstanceId owner;
	assert(sessions.RemoveSession(kSessionId, removed, owner));
	assert(removed == first && owner == kHubId);
	assert(!sessions.GetPlayerId(kSessionId) && !sessions.GetSessionId(first));
	assert(!sessions.RemoveSession(kSessionId, removed, owner));
	assert(removed == first && owner == kHubId);

	constexpr std::uint64_t kReconnectedSessionId = kSessionId + 16'384;
	const auto second = sessions.RegisterSession(kReconnectedSessionId, kHubId);
	assert(static_cast<std::uint64_t>(second) == static_cast<std::uint64_t>(first) + 1);
	assert(!sessions.RemoveSession(kSessionId, removed, owner));
	assert(sessions.GetPlayerId(kReconnectedSessionId) == second);
	sessions.Clear();
	assert(!sessions.GetPlayerId(kReconnectedSessionId) && !sessions.GetSessionId(second));
	assert(!sessions.ChangeOwner(second, kHubId, kMapId));
	assert(sessions.RegisterSession(kSessionId + 2, kHubId) > second);
}

void CheckOwnerChange()
{
	Session::CPlayerSessionRegistry sessions;
	PlayerId removed;
	ContentsInstanceId owner;
	const auto moved = sessions.RegisterSession(kSessionId, kHubId);
	assert(sessions.ChangeOwner(moved, kHubId, kMapId));
	assert(!sessions.ChangeOwner(moved, kHubId, kHubId));
	assert(sessions.RemoveSession(kSessionId, removed, owner));
	assert(removed == moved && owner == kMapId);

	const auto disconnected = sessions.RegisterSession(kSessionId + 1, kHubId);
	assert(sessions.RemoveSession(kSessionId + 1, removed, owner));
	assert(removed == disconnected && owner == kHubId);
	assert(!sessions.ChangeOwner(disconnected, kHubId, kMapId));
}

void CheckConcurrentOwnerChange()
{
	Session::CPlayerSessionRegistry sessions;
	for (int i = 0; i < 64; ++i)
	{
		const auto sessionId = kSessionId + static_cast<std::uint64_t>(i);
		const auto playerId = sessions.RegisterSession(sessionId, kHubId);
		std::barrier start(2);
		bool changed = false;
		std::thread changeOwner([&]()
			{
				start.arrive_and_wait();
				changed = sessions.ChangeOwner(playerId, kHubId, kMapId);
			});

		start.arrive_and_wait();
		PlayerId removed;
		ContentsInstanceId owner;
		const bool didRemove = sessions.RemoveSession(sessionId, removed, owner);
		changeOwner.join();
		assert(didRemove && removed == playerId && owner == (changed ? kMapId : kHubId));
		assert(!sessions.GetPlayerId(sessionId) && !sessions.GetSessionId(playerId));
	}
}

int main(void)
{
	CheckRegistration();
	CheckOwnerChange();
	CheckConcurrentOwnerChange();
	return 0;
}
