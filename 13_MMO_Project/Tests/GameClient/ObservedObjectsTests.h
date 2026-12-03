#pragma once

struct SUnsupportedObservedObject final : Game::SObjectData
{
	SUnsupportedObservedObject() : SObjectData(static_cast<GameData::EObjectType>(255)) {}
	bool writeExtra(NetworkCommonLib::CSerializableBuffer&) const noexcept override { return false; }
	bool readExtra(NetworkCommonLib::CSerializableBuffer&) noexcept override { return false; }
	bool readExtra(NetworkCommonLib::CSerializableBufferView&) noexcept override { return false; }
};

inline bool TestObservedObjects()
{
	Game::CObservedObjects first, second;
	Game::CWorldMoveResponse world;
	const Game::SObservedObject* applied = nullptr;
	Game::SNotiSpawn spawn;
	if (first.Apply(spawn, world, applied)) return false;
	spawn.m_upObject = std::make_unique<Game::SCharacterObjectData>();
	if (first.Apply(spawn, world, applied)) return false;
	spawn.m_upObject = std::make_unique<SUnsupportedObservedObject>();
	spawn.m_upObject->m_netEntityId = 1;
	if (first.Apply(spawn, world, applied) || !first.GetObjects().empty()) return false;
	auto character = std::make_unique<Game::SCharacterObjectData>();
	constexpr std::uint64_t id = 0x100000001ULL;
	character->m_netEntityId = id;
	character->m_xCm = -121;
	character->m_yCm = 212;
	character->m_nickname = L"첫 이름";
	spawn.m_upObject = std::move(character);
	// Out-of-phase packets must not even overwrite or erase a pre-existing ID.
	Game::CWorldMoveResponse active;
	active.OnCompletionSubmitted();
	if (!first.Apply(spawn, active, applied) || !applied) return false;
	spawn.m_upObject->m_xCm = 999;
	auto ignored = [&] {
		return first.Apply(spawn, world, applied) && !applied && !first.Remove(id, world) &&
			first.GetObjects().size() == 1 && first.GetObjects().at(id).m_xCm == -121;
	};
	if (!ignored()) return false; // Idle
	world.OnSubmitted(7);
	if (!ignored()) return false; // Waiting
	Game::SResWorldMove approval{};
	approval.m_mapId = 7;
	approval.m_instanceId = 9;
	if (!world.Apply(approval) || !ignored()) return false; // Loading
	world.OnCompletionSubmitted();
	Game::SResWorldMoveCompletion rejected{};
	rejected.m_result = GameData::EResultCode::Rejected;
	if (!world.ApplyCompletion(rejected) || !ignored() || !first.ClearIfRejected(world) || !first.GetObjects().empty()) return false;

	world = active;
	spawn.m_upObject->m_xCm = -121;
	if (!first.Apply(spawn, world, applied) || !applied || !second.Apply(spawn, world, applied) || !applied) return false;
	Game::SResWorldMoveCompletion completed{};
	completed.m_netEntityId = 55;
	if (!world.ApplyCompletion(completed) || first.ClearIfRejected(world)) return false;
	auto& changed = static_cast<Game::SCharacterObjectData&>(*spawn.m_upObject);
	changed.m_xCm = 10;
	changed.m_yCm = -20;
	changed.m_nickname = L"새 이름";
	if (!first.Apply(spawn, world, applied)) return false;
	changed.m_netEntityId = 1; // 같은 하위 32비트, 다른 객체
	if (!first.Apply(spawn, world, applied)) return false;
	spawn.m_upObject.reset();
	const auto& a = first.GetObjects().at(id);
	const auto& b = second.GetObjects().at(id);
	if (first.GetObjects().size() != 2 || a.m_objectType != GameData::EObjectType::Character ||
		a.m_xCm != 10 || a.m_yCm != -20 || a.m_nickname != L"새 이름" ||
		b.m_xCm != -121 || b.m_yCm != 212 || b.m_nickname != L"첫 이름") return false;
	Game::SNotiDespawn despawn;
	despawn.m_netEntityId = id;
	if (!first.Remove(despawn.m_netEntityId, world) || !first.Remove(despawn.m_netEntityId, world)) return false;
	if (first.GetObjects().size() != 1 || !first.GetObjects().contains(1) || !second.GetObjects().contains(id)) return false;
	first.Clear();
	return first.GetObjects().empty() && second.GetObjects().size() == 1;
}
