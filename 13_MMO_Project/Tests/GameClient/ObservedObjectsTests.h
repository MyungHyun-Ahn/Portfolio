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
	GameClientLib::CObservedObjects first, second;
	GameClientLib::CWorldEntryState world;
	const GameClientLib::SObservedObject* applied = nullptr;
	Game::SNotiSpawn spawn;
	spawn.m_upObject = std::make_unique<Game::SCharacterObjectData>();
	if (first.ApplySpawn(*spawn.m_upObject, world, 100, applied)) return false;
	spawn.m_upObject = std::make_unique<SUnsupportedObservedObject>();
	spawn.m_upObject->m_netEntityId = 1;
	if (first.ApplySpawn(*spawn.m_upObject, world, 100, applied) || !first.GetObjects().empty()) return false;
	auto character = std::make_unique<Game::SCharacterObjectData>();
	constexpr std::uint64_t id = 0x100000001ULL;
	character->m_netEntityId = id;
	character->m_xCm = -121;
	character->m_yCm = 212;
	character->m_nickname = L"첫 이름";
	spawn.m_upObject = std::move(character);
	// Out-of-phase packets must not even overwrite or erase a pre-existing ID.
	GameClientLib::CWorldEntryState active;
	active.OnCompletionSubmitted();
	if (!first.ApplySpawn(*spawn.m_upObject, active, 100, applied) || !applied) return false;
	spawn.m_upObject->m_xCm = 999;
	auto ignored = [&] {
		return first.ApplySpawn(*spawn.m_upObject, world, 100, applied) && !applied && !first.Remove(id, world) &&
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
	if (!first.ApplySpawn(*spawn.m_upObject, world, 100, applied) || !applied || !second.ApplySpawn(*spawn.m_upObject, world, 100, applied) ||
		!applied) return false;
	Game::SResWorldMoveCompletion completed{};
	completed.m_netEntityId = 55;
	if (!world.ApplyCompletion(completed) || first.ClearIfRejected(world)) return false;
	auto& changed = static_cast<Game::SCharacterObjectData&>(*spawn.m_upObject);
	changed.m_xCm = 10;
	changed.m_yCm = -20;
	changed.m_nickname = L"새 이름";
	if (!first.ApplySpawn(*spawn.m_upObject, world, 100, applied)) return false;
	changed.m_netEntityId = 1; // 같은 하위 32비트, 다른 객체
	if (!first.ApplySpawn(*spawn.m_upObject, world, 100, applied)) return false;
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

// 몬스터도 캐릭터와 같은 목록에 들어간다. 종류별 값(MonsterId)만 다르고 이동 목록에는 들어가지 않는다.
inline bool TestObservedMonster()
{
	GameClientLib::CObservedObjects objects;
	GameClientLib::CWorldEntryState world;
	world.OnCompletionSubmitted();
	const GameClientLib::SObservedObject* applied = nullptr;
	Game::SNotiSpawn spawn;
	auto monster = std::make_unique<Game::SMonsterObjectData>();
	constexpr std::uint64_t id = 0x100000003ULL;
	monster->m_netEntityId = id;
	monster->m_xCm = 3000;
	monster->m_yCm = -3000;
	monster->m_monsterId = 2;
	monster->m_hp = 30;
	monster->m_maxHp = 150;
	spawn.m_upObject = std::move(monster);
	if (!objects.ApplySpawn(*spawn.m_upObject, world, 100, applied) || !applied) return false;
	const auto& object = objects.GetObjects().at(id);
	if (applied != &object || object.m_objectType != GameData::EObjectType::Monster || object.m_monsterId != 2 || object.m_hp != 30 || object.m_maxHp != 150 ||
		object.m_xCm != 3000 || object.m_yCm != -3000 || !object.m_nickname.empty() || objects.GetNextPoint(id)) return false;
	// 움직이지 않으므로 진행해도 좌표가 그대로이고 이동 통지를 부르지 않는다.
	bool moved = false;
	objects.Step(1.0, [&moved](std::uint64_t, GameCoreLib::Geometry::SCoord2D) { moved = true; });
	if (moved || object.m_xCm != 3000) return false;
	// 캐릭터를 함께 넣어도 서로의 종류별 값이 섞이지 않는다.
	auto character = std::make_unique<Game::SCharacterObjectData>();
	character->m_netEntityId = id + 1;
	character->m_nickname = L"이름";
	character->m_hp = 80;
	character->m_maxHp = 100;
	spawn.m_upObject = std::move(character);
	if (!objects.ApplySpawn(*spawn.m_upObject, world, 100, applied) || !applied || applied->m_monsterId != 0 || applied->m_hp != 80 ||
		applied->m_maxHp != 100 || applied->m_nickname != L"이름") return false;
	// 스킬 효과(지속 범위, 투사체)도 같은 목록에 들어간다. 투사체의 목적지는 이동 목록에 들어간다.
	auto areaEffect = std::make_unique<Game::SAreaEffectObjectData>();
	areaEffect->m_netEntityId = id + 2;
	areaEffect->m_casterId = 77;
	areaEffect->m_skillId = 4;
	areaEffect->m_xCm = 10;
	areaEffect->m_yCm = -20;
	areaEffect->m_aimXCm = 10;
	areaEffect->m_aimYCm = -20;
	spawn.m_upObject = std::move(areaEffect);
	if (!objects.ApplySpawn(*spawn.m_upObject, world, 0, applied) || !applied || applied->m_objectType != GameData::EObjectType::AreaEffect ||
		applied->m_casterId != 77 || applied->m_skillId != 4 || applied->m_aimXCm != 10 || applied->m_aimYCm != -20 ||
		objects.GetNextPoint(id + 2)) return false;
	auto projectile = std::make_unique<Game::SProjectileObjectData>();
	projectile->m_netEntityId = id + 3;
	projectile->m_isMoving = true;
	projectile->m_destXCm = 500;
	projectile->m_casterId = 77;
	projectile->m_skillId = 6;
	spawn.m_upObject = std::move(projectile);
	if (!objects.ApplySpawn(*spawn.m_upObject, world, 1200, applied) || !applied || applied->m_objectType != GameData::EObjectType::Projectile ||
		applied->m_casterId != 77 || applied->m_skillId != 6 || objects.GetObjects().size() != 4) return false;
	const auto projectileDestination = objects.GetNextPoint(id + 3);
	if (!projectileDestination || projectileDestination->m_xCm != 500) return false;
	// 퇴장은 종류와 무관하다.
	return objects.Remove(id, world) && objects.Remove(id + 2, world) && objects.Remove(id + 3, world) &&
		objects.GetObjects().size() == 1 && objects.GetObjects().contains(id + 1) && !objects.GetNextPoint(id + 3);
}

// 긴 프레임 직후 방향 전환: UE·더미는 진행 → 수신 순서로 부른다.
// 긴 프레임(0.5초)은 이전 이동에만 적용되고, 그 뒤 받은 방향 전환은 다음 프레임부터 시작 좌표를 거쳐 진행한다.
inline bool TestObservedLongFrameTurn()
{
	GameClientLib::CObservedObjects objects;
	GameClientLib::CWorldEntryState world;
	world.OnCompletionSubmitted();
	const GameClientLib::SObservedObject* applied = nullptr;
	Game::SNotiSpawn spawn;
	auto character = std::make_unique<Game::SCharacterObjectData>();
	constexpr std::uint64_t id = 0x100000002ULL;
	character->m_netEntityId = id;
	spawn.m_upObject = std::move(character);
	if (!objects.ApplySpawn(*spawn.m_upObject, world, 100, applied) || !applied) return false;
	Game::SMoveStartData start{};
	start.m_netEntityId = id;
	start.m_destXCm = 1000;
	if (!objects.ApplyMoveStart(start, world)) return false;
	const auto& object = objects.GetObjects().at(id);
	auto ignore = [](std::uint64_t, GameCoreLib::Geometry::SCoord2D) {};
	objects.Step(0.5, ignore); // 긴 프레임: 진행
	if (object.m_xCm != 50 || object.m_yCm != 0) return false;
	start.m_startXCm = 60;
	start.m_startYCm = 0;
	start.m_destXCm = 60;
	start.m_destYCm = 1000;
	if (!objects.ApplyMoveStart(start, world)) return false; // 같은 프레임: 수신
	if (object.m_xCm != 50 || object.m_yCm != 0) return false;
	objects.Step(0.2, ignore); // 다음 프레임은 그 프레임 시간(20 cm)만큼만 간다. 시작 좌표까지 10, 새 방향으로 10이다.
	return object.m_xCm == 60 && object.m_yCm == 10;
}

// 이동 시작을 받은 객체가 시작 좌표를 거쳐 가는지 본다. 속도는 100 cm/s다.
inline bool TestObservedMoveVia()
{
	GameClientLib::CObservedObjects objects;
	GameClientLib::CWorldEntryState world;
	world.OnCompletionSubmitted();
	constexpr std::uint64_t id = 0x100000003ULL;
	Game::SCharacterObjectData character;
	character.m_netEntityId = id;
	auto place = [&](int x, int y) { // 멈춰 있는 새 객체로 되돌린다.
		character.m_xCm = x;
		character.m_yCm = y;
		const GameClientLib::SObservedObject* applied = nullptr;
		return objects.ApplySpawn(character, world, 100, applied) && applied;
	};
	auto move = [&](int startX, int startY, int destX, int destY) {
		Game::SMoveStartData start{};
		start.m_netEntityId = id;
		start.m_startXCm = startX;
		start.m_startYCm = startY;
		start.m_destXCm = destX;
		start.m_destYCm = destY;
		return objects.ApplyMoveStart(start, world);
	};
	int movedCount = 0;
	auto step = [&](double seconds) { objects.Step(seconds, [&](std::uint64_t, GameCoreLib::Geometry::SCoord2D) { ++movedCount; }); };
	auto isAt = [&](double x, double y) {
		const auto& object = objects.GetObjects().at(id);
		return std::hypot(object.m_xCm - x, object.m_yCm - y) < 1e-9;
	};

	// 0. 시작 좌표에 서 있으면 바라볼 점은 시작 좌표가 아니라 그다음 점이다. 시작 좌표면 방향이 없어 한 프레임 서 있는 것으로 보인다.
	if (!place(0, 0) || !move(0, 0, 100, 0) || objects.GetNextPoint(id)->m_xCm != 100) return false;
	step(0.5);
	if (!move(50, 0, 50, 500) || objects.GetNextPoint(id)->m_yCm != 500) return false;
	// 갈 곳이 없으면 이동 중으로 두지 않는다.
	if (!place(0, 0) || !move(0, 0, 0, 0) || objects.GetNextPoint(id)) return false;
	movedCount = 0;
	step(0.1);
	if (movedCount != 0) return false;

	// 1. 모서리 (100, 0)에 20 cm 못 미쳐 다음 구간을 받는다. 모서리까지 걸어간 뒤 꺾는다. 바라볼 점도 모서리가 먼저다.
	if (!place(0, 0) || !move(0, 0, 100, 0)) return false;
	step(0.8);
	if (!move(100, 0, 100, 500) || !isAt(80, 0) || objects.GetNextPoint(id)->m_yCm != 0) return false;
	step(0.3);
	if (!isAt(100, 10) || objects.GetNextPoint(id)->m_yCm != 500) return false;

	// 2. ㄷ자 길의 짧은 구간 셋이 한꺼번에 온다. 앞의 모서리를 버리지 않고 모두 지난다.
	if (!place(0, 0) || !move(0, 0, 50, 0) || !move(50, 0, 50, 40) || !move(50, 40, -300, 40)) return false;
	step(0.5);
	if (!isAt(50, 0)) return false;
	step(0.2);
	if (!isAt(50, 20)) return false;
	step(0.3);
	if (!isAt(40, 40)) return false;

	// 3. 시작 좌표를 이미 지나쳤으면 뒤로 걷지 않고 바로 옮긴다. 목적지에 닿아 멈춘 뒤에 받아도 같다.
	for (const double seconds : {0.975, 1.0})
	{
		if (!place(0, 0) || !move(0, 0, 100, 0)) return false;
		step(seconds);
		if (!isAt(100 * seconds, 0) || !move(90, 0, 90, 500) || !isAt(90, 0)) return false;
	}
	// 서 있는 자리에서 목적지만 바꾼 뒤에도 같다.
	if (!place(0, 0) || !move(0, 0, 200, 0)) return false;
	step(1);
	if (!move(100, 0, 500, 0) || !move(90, 0, 90, 500) || !isAt(90, 0)) return false;

	// 4. 걸어갈 거리가 150 cm를 넘으면 바로 옮긴다. 거리는 남은 모서리를 거쳐서 잰다. 직선으로는 (0, 0)에서 (0, 60)까지 60 cm다.
	if (!place(0, 0) || !move(0, 0, 60, 0) || !move(60, 0, 60, 60) || !isAt(0, 0) || !move(60, 60, 0, 60)) return false;
	if (!isAt(0, 0) || !move(0, 60, 0, 500) || !isAt(0, 60)) return false;
	step(0.1);
	if (!isAt(0, 70)) return false;

	// 5. 정지 통지는 남은 모서리를 버리고 그 좌표에 세운다.
	if (!place(0, 0) || !move(0, 0, 100, 0) || !move(100, 0, 100, 500)) return false;
	Game::SNotiMoveStop stop{};
	stop.m_netEntityId = id;
	stop.m_xCm = 30;
	objects.ApplyMoveStop(stop, world);
	step(1);
	if (!isAt(30, 0) || objects.GetNextPoint(id)) return false;

	// 6. 시작 좌표와 목적지가 같으면 거기까지 걸어가서 멈춘다. 서 있던 객체는 바로 옮긴다.
	if (!place(0, 0) || !move(0, 0, 100, 0) || !move(50, 0, 50, 0) || !isAt(0, 0)) return false;
	step(0.3);
	if (!isAt(30, 0)) return false;
	step(1);
	if (!isAt(50, 0) || objects.GetNextPoint(id)) return false;
	return move(60, 0, 60, 0) && isAt(60, 0) && !objects.GetNextPoint(id);
}
