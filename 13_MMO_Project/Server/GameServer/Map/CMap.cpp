#include "pch.h"
#include "Session/CPlayerSessionRegistry.h"
#include "Map/CMapManager.h"
#include "CGameServer.h"
#include "Object/CObject.h"
#include "Skill/CSkillManager.h"
#include "Object/CUnit.h"
#include "Object/Character/CCharacter.h"
#include "Map/Spawner/CSpawner.h"
#include "Object/Monster/CMonsterAI.h"
#include "Object/Monster/CMonster.h"
#include "Map/CListPacketManager.h"
#include "Map/Sector/CSector.h"
#include "Map/Sector/CSectorGrid.h"
#include "Contents/CPlayerContents.h"
#include "Map/CMap.h"

namespace GameServer::Map
{
	CMap::CMap(ContentsRuntimeLib::ContentsInstanceId instanceId, const GameData::Server::World::SMapRow &mapData, CGameServer &server,
		CMapManager &mapManager)
		: Contents::CPlayerContents(instanceId, server)
		, m_mapId(mapData.GetMapId())
		, m_spawnPosition(GameCoreLib::Geometry::ToCoord2D({mapData.GetSpawnXCm(), mapData.GetSpawnYCm()}))
		, m_mapData(mapData)
		, m_navMesh(*GameData::Server::World::CMapTable::FindNavMesh(mapData.GetMapId()))
		, m_mapManager(mapManager)
		, m_sectorGrid(*this, *GameData::Server::World::CMapTable::FindSectorLayout(mapData.GetMapId()), mapManager.GetSectorViewRadius())
		, m_emptySince(std::chrono::steady_clock::now())
	{
		loadSpawners();
	}

	CMap::~CMap() = default;

	uint32 CMap::GetMapId() const noexcept
	{
		return m_mapId;
	}

	std::optional<uint32> CMap::GetOccupancyIfNotFull() const noexcept
	{
		const auto occupancy = m_occupancy.load();
		if (occupancy >= m_mapData.GetMaxUserCount())
		{
			return std::nullopt;
		}
		return occupancy;
	}

	uint32 CMap::GetOccupancy() const noexcept
	{
		return m_occupancy.load(std::memory_order_relaxed);
	}

	bool CMap::TryReserveWorldMoveLocked() noexcept
	{
		// 정원 미만일 때만 한 자리를 늘린다. 경합에서 지면 갱신된 값으로 다시 확인한다.
		auto occupancy = m_occupancy.load();
		while (occupancy < m_mapData.GetMaxUserCount())
		{
			if (m_occupancy.compare_exchange_weak(occupancy, occupancy + 1))
			{
				return true;
			}
		}
		return false;
	}

	void CMap::CancelWorldMoveReservation() noexcept
	{
		m_occupancy.fetch_sub(1);
	}

	bool CMap::IsIdle()
	{
		const std::chrono::seconds idleTimeout(m_mapData.GetIdleTimeoutSeconds());
		if (m_occupancy.load() != 0 || std::chrono::steady_clock::now() - m_emptySince < idleTimeout)
		{
			return false;
		}

		std::lock_guard worldMoveQueueLock(m_worldMoveQueueLock);
		return !m_isWorldMoveQueueClosed;
	}

	bool CMap::QueueWorldMove(PlayerId playerId, CCharacterPtr &&spCharacter, WorldMoveApproval &&approve)
	{
		std::lock_guard worldMoveQueueLock(m_worldMoveQueueLock);
		if (m_isWorldMoveQueueClosed)
		{
			return false;
		}
		m_worldMoveQueue.emplace_back(playerId, std::move(spCharacter), std::move(approve));
		return true;
	}

	void CMap::CloseWorldMoveQueue()
	{
		WorldMoveVec discarded;
		{
			std::lock_guard worldMoveQueueLock(m_worldMoveQueueLock);
			m_isWorldMoveQueueClosed = true;
			discarded.swap(m_worldMoveQueue);
		}
		// 버린 인계가 차지하던 자리를 돌려준다.
		m_occupancy.fetch_sub(static_cast<uint32>(discarded.size()));
	}

	void CMap::OnUpdate(std::chrono::milliseconds frameInterval)
	{
		std::chrono::steady_clock::duration elapsed{};
		{
			PROFILE_SCOPE("Map.Update", elapsed);
			// 프레임 중 송신은 세션 큐에 넣기만 하고, 프레임이 끝나면 세션마다 한 번 IOCP 워커에 송신 시작을 넘긴다.
			m_server.BeginDeferredSend();

			updateFrame(frameInterval);

			PROFILE_SCOPE("Map.FlushSend");
			m_server.FlushDeferredSend();
		}

		if (elapsed > frameInterval)
		{
			MHLib::utils::g_pLogger->WriteLog(MHLib::utils::ELogLevel::Error, L"GameServer", 0, std::source_location::current(),
				L"event=slow_map_frame map_id=%u instance_id=%llu players=%zu elapsed_us=%lld limit_ms=%lld"
				L" | 맵 프레임 처리가 프레임 간격을 넘었습니다.",
				m_mapId, GetInstanceId(), m_players.size(),
				static_cast<int64>(std::chrono::duration_cast<std::chrono::microseconds>(elapsed).count()),
				static_cast<int64>(frameInterval.count()));
		}
	}

	void CMap::updateFrame(std::chrono::milliseconds frameInterval)
	{
		// 1. 끊긴 플레이어 제거와 인계 큐 수령: 틱 시작에 받은 캐릭터를 명단에 넣고 입장 대기로 둔다. 대기 기한이 지난 플레이어는 연결을 끊는다.
		removeDisconnectedPlayers();
		acceptIncomingPlayers();
		disconnectExpiredPendingPlayers();

		// 2. 플레이어 패킷 처리: 입장 확정(스폰, 섹터 등록)과 맵 인계(섹터 제거)는 처리하는 그 자리에서 반영한다.
		Contents::CPlayerContents::OnUpdate(frameInterval);

		// 3. 몬스터 행동: 활성 섹터의 몬스터가 대상을 정하고 쫓아가 스킬을 쓴다. 이번 스텝에 모서리에 닿는 몬스터는 다음 구간을 잇는다.
		//    걷기 시작한 것을 알리므로 아래의 송신보다 먼저 한다.
		//    모은 목록은 6번의 몬스터 스킬 갱신까지 쓴다. 그사이에는 몬스터가 맵에서 빠지지 않는다. 몬스터는 플레이어의 스킬에만 죽는다.
		const double tickSeconds = std::chrono::duration<double>(frameInterval).count();
		auto monsters = collectActiveMonsters();
		updateMonsterStates(monsters, tickSeconds);

		// 모인 이동 시작을 섹터마다 한 번에 보낸다.
		// - 이동하기 전이라 섹터 이동 통지보다 먼저 간다.
		m_sectorGrid.FlushMoveStart();

		// 4. 몬스터 Update: 이동 한 스텝과 섹터 이동.
		//    3번에서 이은 모서리를 여기서 지난다. 플레이어가 먼저 움직이면, 그때 시야에 들어온 플레이어는 모서리 앞의 좌표와
		//    모서리 뒤의 목적지를 받아 모서리를 깎아 걷는 몬스터를 보게 된다.
		updateMonsters(monsters, tickSeconds);

		// 5. 플레이어 Update: 이동 한 스텝과 섹터 이동.
		updatePlayers(tickSeconds);

		// 6. 스킬 갱신: 끝나는 시각이 지난 시전을 발동한다. 이동과 섹터 반영이 모두 끝난 좌표와 시야로 판정하고 알리므로,
		//    같은 프레임에 시야에 들어온 플레이어도 시전자의 스폰을 발동보다 먼저 받는다. 시전자가 놓은 지속 범위와 투사체도 여기서 갱신한다.
		updateSkills(monsters, tickSeconds);

		// 7. 몬스터 생성: 리스폰 시각이 된 몬스터를 스포너가 낸다. 소멸(사망)은 피해를 준 자리(스킬 발동)에서 바로 맵에서 뺀다.
		updateSpawners();

		// 유휴 판정: 자리가 차 있는 동안에는 유휴 시작 시각을 미룬다.
		if (m_occupancy.load() != 0)
		{
			m_emptySince = std::chrono::steady_clock::now();
		}
		else if (IsIdle())
		{
			m_mapManager.RequestRetireMap(*this);
		}
	}

	MonsterVec CMap::collectActiveMonsters() const
	{
		MonsterVec monsters;
		m_sectorGrid.ForEachActiveObject([&monsters](Object::CObject &object)
		{
			if (object.GetObjectType() == GameData::EObjectType::Monster)
			{
				monsters.push_back(static_cast<Object::Monster::CMonster *>(&object));
			}
		});

		return monsters;
	}

	void CMap::updateMonsterStates(MonsterVec &monsters, double tickSeconds)
	{
		uint32 remainingActionCount = GameData::Server::Global::CGlobalKeyTable::GetMaxMonsterActionsPerFrame();
		std::chrono::steady_clock::duration elapsed{};
		{
			PROFILE_SCOPE("Map.MonsterAI", elapsed);
			// 몬스터를 오래 기다린 순으로 정렬한다.
			std::sort(monsters.begin(), monsters.end(), [](Object::Monster::CMonster *pLeft, Object::Monster::CMonster *pRight)
				{
					return pLeft->GetAI().GetNextActionAt() < pRight->GetAI().GetNextActionAt();
				});

			for (auto *pMonster : monsters)
			{
				pMonster->GetAI().UpdateState(tickSeconds, remainingActionCount);
			}
		}

		// 행동을 상한까지 쓴 프레임만 따로 한 번 더 기록한다. 건수는 행동이 다음 프레임으로 밀렸을 수 있는 프레임 수다.
		if (remainingActionCount == 0)
		{
			PROFILE_RECORD("Map.MonsterAI.ActionLimit", elapsed);
		}
	}

	void CMap::updateMonsters(const MonsterVec &monsters, double tickSeconds)
	{
		for (auto *pMonster : monsters)
		{
			pMonster->OnUpdate(tickSeconds);
		}
	}

	void CMap::updatePlayers(double tickSeconds)
	{
		for (const auto &[playerId, spCharacter] : m_players)
		{
			// 입장 대기 중이거나, 목적지가 없으면 이동하지 않는다.
			// - 현재 Character의 OnUpdate는 이동만 하므로 목적지가 없으면 거른다.
			// - 나중에 다른 행동이 추가되면 조건 체크 변경 필요
			if (IsWorldMovePending(playerId) || !spCharacter->GetDestination())
			{
				continue;
			}

			// 거쳐 갈 점과 목적지가 모두 걸을 수 있는 땅이므로 스텝 전후 좌표 모두 맵 안이다.
			const auto oldCell = *m_sectorGrid.FindCell(spCharacter->GetPosition());
			spCharacter->OnUpdate(tickSeconds);
			const auto newCell = *m_sectorGrid.FindCell(spCharacter->GetPosition());
			if (oldCell.m_x != newCell.m_x || oldCell.m_y != newCell.m_y)
			{
				movePlayerSector(playerId, *spCharacter, oldCell, newCell);
			}

			// 도착은 통지하지 않는다. 받는 쪽도 시작점·목적지·속도로 같은 곳에서 멈춘다.
			if (!spCharacter->GetDestination())
			{
				const auto position = spCharacter->GetPosition();
				MHLib::utils::g_pLogger->WriteLog(MHLib::utils::ELogLevel::Debug, L"GameServer", 0, std::source_location::current(),
					L"event=move_arrived player_id=%llu net_entity_id=%llu x_cm=%d y_cm=%d | 목적지에 도착했습니다.",
					static_cast<uint64>(playerId), static_cast<uint64>(spCharacter->GetNetEntityId()),
					GameCoreLib::Geometry::RoundToCm(position.m_xCm), GameCoreLib::Geometry::RoundToCm(position.m_yCm));
			}
		}
	}

	void CMap::updateSkills(const MonsterVec &monsters, double tickSeconds)
	{
		// 플레이어의 스킬에 죽은 몬스터는 바로 맵에서 빠져 monsters의 포인터가 끊기므로 몬스터를 먼저 갱신한다.
		for (auto *pMonster : monsters)
		{
			pMonster->GetSkillManager().OnUpdate(tickSeconds);
		}

		for (const auto &[playerId, spCharacter] : m_players)
		{
			// 입장 대기 중인 플레이어는 스킬을 쓸 수 없으므로 시전 중이 아니다.
			spCharacter->GetSkillManager().OnUpdate(tickSeconds);
		}
	}

	void CMap::movePlayerSector(PlayerId playerId, const Object::Character::CCharacter &character, Map::Sector::SSectorCell oldCell, Map::Sector::SSectorCell newCell)
	{
		const auto netEntityId = character.GetNetEntityId();
		m_sectorGrid.MoveObject(netEntityId, newCell);
		MHLib::utils::g_pLogger->WriteLog(MHLib::utils::ELogLevel::Debug, L"GameServer", 0, std::source_location::current(),
			L"event=sector_moved player_id=%llu net_entity_id=%llu from_x=%u from_y=%u to_x=%u to_y=%u | 섹터를 옮겼습니다.",
			static_cast<uint64>(playerId), static_cast<uint64>(netEntityId), oldCell.m_x, oldCell.m_y, newCell.m_x, newCell.m_y);

		// 이동한 플레이어 자신은 건너뛴다. 조회 반경보다 멀리 건너뛰면 새 범위에 자기 섹터가 들어간다.
		// 상대 객체는 이동한 플레이어가 받을 목록에 더하고, 상대가 플레이어면 받을 명단에 모아 이동한 쪽의 통지를 한 번에 보낸다.
		auto &listPacketManager = m_sectorGrid.GetListPacketManager(newCell);
		PlayerIdVec leavingPlayerIds;
		m_sectorGrid.ForEachObjectInViewExcept(oldCell, newCell, [&](const Object::CObject &object)
		{
			if (object.GetNetEntityId() == netEntityId)
			{
				return true;
			}

			listPacketManager.AddDespawn(object.GetNetEntityId(), playerId);
			if (object.GetObjectType() == GameData::EObjectType::Character)
			{
				leavingPlayerIds.push_back(static_cast<const Object::Character::CCharacter &>(object).GetPlayerId());
			}
			return true;
		});
		if (!leavingPlayerIds.empty())
		{
			m_server.SendPacketToPlayers(leavingPlayerIds, Game::MakePacketNotiDespawn(static_cast<uint64>(netEntityId)));
		}

		PlayerIdVec enteringPlayerIds;
		m_sectorGrid.ForEachObjectInViewExcept(newCell, oldCell, [&](const Object::CObject &object)
		{
			if (object.GetNetEntityId() == netEntityId)
			{
				return true;
			}

			listPacketManager.AddSpawn(object.MakeSpawnData(), playerId);
			if (object.GetObjectType() == GameData::EObjectType::Character)
			{
				enteringPlayerIds.push_back(static_cast<const Object::Character::CCharacter &>(object).GetPlayerId());
			}
			return true;
		});
		listPacketManager.Flush(playerId);

		// 이동 중이므로 목적지가 함께 간다. 받는 쪽은 이어서 시뮬레이션한다.
		if (!enteringPlayerIds.empty())
		{
			m_server.SendPacketToPlayers(enteringPlayerIds, Game::MakePacketNotiSpawn(character.MakeSpawnData()));
		}
	}

	void CMap::acceptIncomingPlayers()
	{
		WorldMoveVec incoming;
		{
			std::lock_guard worldMoveQueueLock(m_worldMoveQueueLock);
			incoming.swap(m_worldMoveQueue);
		}
		for (auto &[playerId, spCharacter, approve] : incoming)
		{
			acceptWorldMove(playerId, std::move(spCharacter), approve);
		}
	}

	void CMap::disconnectExpiredPendingPlayers()
	{
		const auto now = std::chrono::steady_clock::now();
		for (const auto &[playerId, deadline] : m_pendingPlayers)
		{
			if (now < deadline)
			{
				continue;
			}

			// 여기서 명단을 고치지 않는다. 연결을 끊으면 단절 콜백을 받은 다음 프레임이 대기 표시·캐릭터·점유를 정리한다.
			// 정리되기 전에 다시 검사되면 세션이 이미 없어 false가 나오고 로그는 한 번만 남는다.
			if (m_server.DisconnectPlayer(playerId))
			{
				MHLib::utils::g_pLogger->WriteLog(MHLib::utils::ELogLevel::Info, L"GameServer", 0, std::source_location::current(),
					L"event=world_entry_timed_out player_id=%llu instance_id=%llu | 입장 대기 기한이 지나 연결을 끊습니다.",
					static_cast<uint64>(playerId), static_cast<uint64>(GetInstanceId()));
			}
		}
	}

	void CMap::acceptWorldMove(PlayerId playerId, CCharacterPtr spCharacter, const WorldMoveApproval &approve)
	{
		// 대기 명단 등록과 캐릭터 인수를 같은 맵 워커에서 처리한다.
		if (!m_players.try_emplace(playerId, std::move(spCharacter)).second)
		{
			m_occupancy.fetch_sub(1);
			return;
		}

		const std::chrono::seconds worldEntryTimeout(GameData::Server::Global::CGlobalKeyTable::GetWorldEntryTimeoutSeconds());
		m_pendingPlayers.emplace(playerId, std::chrono::steady_clock::now() + worldEntryTimeout);
		if (!approve(m_mapId, GetInstanceId()))
		{
			m_pendingPlayers.erase(playerId);
			m_players.erase(playerId);
			m_occupancy.fetch_sub(1);
		}
	}

	CCharacterPtr CMap::SpawnPendingPlayer(PlayerId playerId)
	{
		if (!m_pendingPlayers.contains(playerId))
		{
			return nullptr;
		}

		// 대기 명단에 있는 플레이어는 맵 명단에도 있다(명단에 넣은 뒤에만 대기에 넣고, 명단에서 뺄 때 대기도 지운다).
		const auto &spCharacter = m_players.find(playerId)->second;

		// 이전 맵의 목적지와 이동 잠금을 지우고(죽어 있으면 살린다) 스폰 좌표에 놓는다. 인계가 끝난 뒤라 출발 맵에 남는 경우가 없다.
		spCharacter->OnEnterMap();
		spCharacter->SetPosition(m_spawnPosition);
		return spCharacter;
	}

	void CMap::SendObjectsInViewTo(const Object::Character::CCharacter &character)
	{
		// 스폰 좌표가 맵 안인 것은 맵 표 검증이 확인했다.
		const auto cell = *m_sectorGrid.FindCell(character.GetPosition());
		const auto playerId = character.GetPlayerId();

		auto &listPacketManager = m_sectorGrid.GetListPacketManager(cell);
		m_sectorGrid.ForEachObjectInView(cell, [playerId, &listPacketManager](const Object::CObject &object)
			{
				listPacketManager.AddSpawn(object.MakeSpawnData(), playerId);
				return true;
			});
		listPacketManager.Flush(playerId);
	}

	bool CMap::ActivatePlayer(const CCharacterPtr &spCharacter)
	{
		// 본인은 NotiMyCharacterStatus와 완료 응답으로 자기 값을 받으므로 스폰 통지에서 뺀다.
		const auto playerId = spCharacter->GetPlayerId();
		if (!EnterObject(spCharacter, playerId))
		{
			return false;
		}

		m_pendingPlayers.erase(playerId);
		return true;
	}

	PlayerIdVec CMap::collectPlayersInView(Map::Sector::SSectorCell cell, std::optional<PlayerId> excludedPlayerId) const
	{
		PlayerIdVec playerIds;
		m_sectorGrid.ForEachPlayerInView(cell, [&playerIds, excludedPlayerId](PlayerId playerId)
		{
			if (playerId == excludedPlayerId)
			{
				return;
			}

			playerIds.push_back(playerId);
		});
		return playerIds;
	}

	PlayerIdVec CMap::collectPlayersInViewExcept(Map::Sector::SSectorCell cell, Map::Sector::SSectorCell exceptCell) const
	{
		PlayerIdVec playerIds;
		m_sectorGrid.ForEachPlayerInViewExcept(cell, exceptCell, [&playerIds](PlayerId playerId)
		{
			playerIds.push_back(playerId);
		});
		return playerIds;
	}

	void CMap::loadSpawners()
	{
		// 이 맵의 배치 행에서 스포너를 만든다. 참조하는 행이 모두 있는 것은 테이블 검증이 확인했다.
		const auto *pPlacements = GameData::Server::Placement::CMapPlacementTable::FindByMapId(m_mapId);
		if (pPlacements == nullptr)
		{
			return;
		}

		const auto now = std::chrono::steady_clock::now();
		m_spawners.reserve(pPlacements->size());
		for (const auto *pPlacement : *pPlacements)
		{
			if (pPlacement->GetPlacementType() != GameData::PlacementType::Spawner)
			{
				continue;
			}

			const auto &spawnerPlacement = *GameData::Server::Placement::CMapSpawnerPlacementTable::Find(pPlacement->GetPlacementId());
			const auto &spawnerData = *GameData::Server::Spawner::CSpawnerTable::Find(spawnerPlacement.GetSpawnerId());
			// 그룹 구성(MonsterId, Count)을 몬스터 한 마리당 원소 하나로 펼친다.
			std::vector<uint32> monsterIds;
			const auto *pMembers = GameData::Server::Spawner::CSpawnGroupMonsterTable::FindBySpawnGroupId(spawnerData.GetSpawnGroupId());
			for (const auto *pMember : *pMembers)
			{
				monsterIds.insert(monsterIds.end(), pMember->GetCount(), pMember->GetMonsterId());
			}
			m_spawners.emplace_back(pPlacement->GetPlacementId(),
				GameCoreLib::Geometry::ToCoord2D({pPlacement->GetXCm(), pPlacement->GetYCm()}),
				spawnerPlacement.GetRadiusCm(), spawnerData.GetRespawnSeconds(), monsterIds, now);
		}
	}

	void CMap::updateSpawners()
	{
		const auto now = std::chrono::steady_clock::now();
		for (auto &spawner : m_spawners)
		{
			spawner.Update(now, *this);
		}
	}

	bool CMap::EnterObject(const CObjectPtr &spObject, std::optional<PlayerId> excludedPlayerId)
	{
		const auto position = spObject->GetPosition();
		const auto cell = m_sectorGrid.FindCell(position);
		if (!cell || !m_sectorGrid.EnterObject(spObject, position))
		{
			return false;
		}

		spObject->SetMap(this);

		// 등록한 뒤에 모으므로 플레이어 본인도 조회 범위에 있다. 뺄 플레이어는 호출자가 정한다.
		const auto receivers = collectPlayersInView(*cell, excludedPlayerId);
		if (!receivers.empty())
		{
			m_server.SendPacketToPlayers(receivers, Game::MakePacketNotiSpawn(spObject->MakeSpawnData()));
		}
		return true;
	}

	void CMap::LeaveObject(NetEntityId netEntityId)
	{
		const auto cell = m_sectorGrid.LeaveObject(netEntityId);
		if (cell)
		{
			notifyDespawn(netEntityId, *cell);
		}
	}

	void CMap::UpdateObjectSector(const Object::CObject &object, GameCoreLib::Geometry::SCoord2D oldPosition)
	{
		const auto oldCell = m_sectorGrid.FindCell(oldPosition);
		const auto newCell = m_sectorGrid.FindCell(object.GetPosition());
		if (!oldCell || !newCell || (oldCell->m_x == newCell->m_x && oldCell->m_y == newCell->m_y))
		{
			return;
		}

		const auto netEntityId = object.GetNetEntityId();
		m_sectorGrid.MoveObject(netEntityId, *newCell);

		// 받는 쪽은 플레이어뿐이다. 옛 범위에만 있는 플레이어는 퇴장을, 새 범위에만 있는 플레이어는 스폰을 받는다.
		// 이동 중이면 스폰에 목적지가 함께 가므로 받는 쪽은 이어서 시뮬레이션한다.
		const auto leavingPlayerIds = collectPlayersInViewExcept(*oldCell, *newCell);
		if (!leavingPlayerIds.empty())
		{
			m_server.SendPacketToPlayers(leavingPlayerIds, Game::MakePacketNotiDespawn(static_cast<uint64>(netEntityId)));
		}

		const auto enteringPlayerIds = collectPlayersInViewExcept(*newCell, *oldCell);
		if (!enteringPlayerIds.empty())
		{
			m_server.SendPacketToPlayers(enteringPlayerIds, Game::MakePacketNotiSpawn(object.MakeSpawnData()));
		}
	}

	void CMap::MoveToSpawn(Object::Character::CCharacter &character)
	{
		// 캐릭터는 맵 안에 있고, 스폰 좌표가 맵 안인 것은 맵 표 검증이 확인했다.
		const auto oldPosition = character.GetPosition();
		const auto oldCell = *m_sectorGrid.FindCell(oldPosition);
		const auto newCell = *m_sectorGrid.FindCell(m_spawnPosition);
		const auto playerId = character.GetPlayerId();
		character.SetPosition(m_spawnPosition);
		if (oldCell.m_x != newCell.m_x || oldCell.m_y != newCell.m_y)
		{
			movePlayerSector(playerId, character, oldCell, newCell);
		}

		// 계속 보고 있는 플레이어에게도 사라졌다가 나타난 것으로 알린다. 이동 통지로 알리면 받는 쪽은 걸어온 것으로 본다.
		auto stayingPlayerIds = collectPlayersInView(newCell, playerId);
		std::erase_if(stayingPlayerIds, [this, oldPosition](PlayerId viewerId)
			{
				return !IsInView(FindCharacter(viewerId)->GetPosition(), oldPosition);
			});
		if (!stayingPlayerIds.empty())
		{
			m_server.SendPacketToPlayers(stayingPlayerIds, Game::MakePacketNotiDespawn(static_cast<uint64>(character.GetNetEntityId())));
			m_server.SendPacketToPlayers(stayingPlayerIds, Game::MakePacketNotiSpawn(character.MakeSpawnData()));
		}
	}

	Object::CObject *CMap::FindObject(NetEntityId netEntityId) const
	{
		return m_sectorGrid.FindObject(netEntityId);
	}

	const GameCoreLib::Navigation::CNavMesh &CMap::GetNavMesh() const noexcept
	{
		return m_navMesh;
	}

	GameCoreLib::Geometry::SCoord2D CMap::ClipRayToBounds(GameCoreLib::Geometry::SCoord2D start, GameCoreLib::Geometry::SCoord2D direction,
		double lengthCm) const noexcept
	{
		const auto min = GameCoreLib::Geometry::ToCoord2D({m_mapData.GetMinXCm(), m_mapData.GetMinYCm()});
		const auto max = GameCoreLib::Geometry::ToCoord2D({m_mapData.GetMaxXCm(), m_mapData.GetMaxYCm()});
		return GameCoreLib::Geometry::ClipRayToBounds(start, direction, lengthCm, min, max);
	}

	Object::Character::CCharacter *CMap::FindCharacter(PlayerId playerId) const
	{
		const auto player = m_players.find(playerId);
		return player != m_players.end() ? player->second.get() : nullptr;
	}

	bool CMap::IsInView(GameCoreLib::Geometry::SCoord2D viewer, GameCoreLib::Geometry::SCoord2D target) const noexcept
	{
		return m_sectorGrid.IsInView(viewer, target);
	}

	bool CMap::IsSameSector(GameCoreLib::Geometry::SCoord2D first, GameCoreLib::Geometry::SCoord2D second) const noexcept
	{
		const auto firstCell = m_sectorGrid.FindCell(first);
		const auto secondCell = m_sectorGrid.FindCell(second);
		return firstCell && secondCell && firstCell->m_x == secondCell->m_x && firstCell->m_y == secondCell->m_y;
	}

	void CMap::ForEachObjectInView(GameCoreLib::Geometry::SCoord2D position, const ObjectVisitor &visit) const
	{
		const auto cell = m_sectorGrid.FindCell(position);
		if (cell)
		{
			m_sectorGrid.ForEachObjectInView(*cell, visit);
		}
	}

	void CMap::ForEachObjectInArea(const GameCoreLib::Geometry::SShape &area, GameData::EObjectType targetType,
		const ObjectVisitor &visit) const
	{
		// 1. 후보를 찾을 사각형을 정한다. 모양을 감싸는 사각형을 그 종류의 가장 큰 몸 반지름만큼 사방으로 넓힌다.
		//    - 판정은 몸 기준이다. 대상 중심이 모양 밖이어도 몸(반지름 r의 원)이 걸치면 겹친다.
		//      그래서 겹칠 수 있는 대상의 중심은 모양에서 r만큼 바깥까지 있을 수 있다.
		//    - 섹터 등록은 중심 기준이다. 몸이 두 섹터에 걸쳐도 중심이 있는 섹터 하나에만 들어 있다.
		//    - 모양이 섹터 경계 가까이 있으면, 몸만 걸친 대상의 중심이 옆 섹터에 있을 수 있다.
		//      모양만 감싼 사각형으로 섹터를 고르면 그 옆 섹터를 돌지 않아 판정해 보지도 못하고 놓친다.
		//    - 넓힌 사각형은 "중심이 이 안에 있어야 몸이 모양에 닿을 수 있는 영역"이다. 이 사각형이 닿는 섹터만 돌면 빠짐없이 찾는다.
		//      대상마다 몸 크기가 달라서 그 종류의 가장 큰 값으로 넓힌다. 작은 대상에는 조금 넉넉할 뿐 틀리지 않는다.
		//    - 경계에서 r보다 멀리 있는 모양은 넓혀도 같은 섹터만 돈다. 경계 가까이 있을 때만 옆 섹터가 더해진다.
		//    투사체의 굵기는 모양(캡슐)에 이미 들어 있다. 여기서 더하는 것은 대상의 몸 반지름뿐이다.
		GameCoreLib::Geometry::SCoord2D min;
		GameCoreLib::Geometry::SCoord2D max;
		GameCoreLib::Geometry::GetShapeBounds(area, min, max);
		const double marginCm = static_cast<double>(GameData::Server::GetMaxBodyRadiusCm(targetType));
		min = {min.m_xCm - marginCm, min.m_yCm - marginCm};
		max = {max.m_xCm + marginCm, max.m_yCm + marginCm};

		// 2. 사각형이 닿는 섹터에서 종류가 맞고, 살아 있고, 몸이 모양에 걸치는 객체만 visit에 넘긴다.
		//    서버 좌표끼리의 판정이라 허용 오차는 쓰지 않는다. 시야로 자르지 않는다.
		m_sectorGrid.ForEachObjectInBounds(min, max, [&area, targetType, &visit](const Object::CObject &object)
		{
			if (object.GetObjectType() != targetType)
			{
				return true;
			}

			// targetType은 캐릭터나 몬스터이므로 종류가 같으면 CUnit이다.
			const auto &unit = static_cast<const Object::CUnit &>(object);
			if (unit.IsDead() ||
				!GameCoreLib::Geometry::OverlapsCircle(area, unit.GetPosition(), static_cast<double>(unit.GetBodyRadiusCm())))
			{
				return true;
			}
			return visit(object);
		});
	}

	bool CMap::SendToPlayer(PlayerId playerId, const ServerNetworkLib::SendPacketPtr &spPacket)
	{
		return m_server.SendPacketToPlayer(playerId, spPacket);
	}

	void CMap::SendToPlayersInView(GameCoreLib::Geometry::SCoord2D position, const ServerNetworkLib::SendPacketPtr &spPacket,
		std::optional<PlayerId> excludedPlayerId)
	{
		const auto cell = m_sectorGrid.FindCell(position);
		if (!cell)
		{
			return;
		}

		m_sectorGrid.GetListPacketManager(*cell).FlushMoveStart();
		const auto receivers = collectPlayersInView(*cell, excludedPlayerId);
		if (!receivers.empty())
		{
			m_server.SendPacketToPlayers(receivers, spPacket);
		}
	}

	CListPacketManager &CMap::GetListPacketManager(GameCoreLib::Geometry::SCoord2D position) noexcept
	{
		return m_sectorGrid.GetListPacketManager(*m_sectorGrid.FindCell(position));
	}

	void CMap::SendToSectorViewers(Map::Sector::SSectorCell cell, const ServerNetworkLib::SendPacketPtr &spPacket)
	{
		const auto receivers = collectPlayersInView(cell);
		if (!receivers.empty())
		{
			m_server.SendPacketToPlayers(receivers, spPacket);
		}
	}

	void CMap::notifyDespawn(NetEntityId netEntityId, Map::Sector::SSectorCell cell)
	{
		m_sectorGrid.GetListPacketManager(cell).FlushMoveStart();
		// 제거한 뒤에 모으므로 사라진 객체 자신은 목록에 없다.
		const auto receivers = collectPlayersInView(cell);
		if (receivers.empty())
		{
			return;
		}

		m_server.SendPacketToPlayers(receivers, Game::MakePacketNotiDespawn(static_cast<uint64>(netEntityId)));
	}

	void CMap::OnPlayerDisconnected(PlayerId playerId)
	{
		m_disconnectedPlayerIds.push_back(playerId);
	}

	void CMap::removeDisconnectedPlayers()
	{
		for (const PlayerId playerId : m_disconnectedPlayerIds)
		{
			const auto player = m_players.find(playerId);
			if (player != m_players.end())
			{
				// 입장 대기 중이었다면 섹터에 등록된 적이 없어 빈 값이 정상이고, 공개된 적이 없으므로 퇴장도 알리지 않는다.
				player->second->OnLeaveMap();
				player->second->SetMap(nullptr);
				LeaveObject(player->second->GetNetEntityId());
			}

			m_pendingPlayers.erase(playerId);
			if (m_players.erase(playerId) != 0)
			{
				m_occupancy.fetch_sub(1);
				MHLib::utils::g_pLogger->WriteLog(MHLib::utils::ELogLevel::Debug, L"GameServer", 0, std::source_location::current(),
					L"event=player_disconnected player_id=%llu had_character=1 owner=map | 맵 플레이어 상태를 정리했습니다.",
					static_cast<uint64>(playerId));
			}
		}
		m_disconnectedPlayerIds.clear();
	}

	bool CMap::MovePlayerTo(PlayerId playerId, CMap &target, WorldMoveApproval &&approve)
	{
		// 접수 뒤에는 캐릭터가 대상 워커의 것이다. 섹터에서 지울 ID를 접수 전에 잡아 두고, 캐릭터가 가리키는 맵도 접수 전에 지운다.
		// 접수가 거절되면 캐릭터가 이 맵에 남으므로 다시 가리키게 한다.
		// 호출자가 확인했으므로 명단에 캐릭터가 있다.
		Object::Character::CCharacter &character = *m_players.find(playerId)->second;
		const auto netEntityId = character.GetNetEntityId();
		character.OnLeaveMap();
		character.SetMap(nullptr);
		if (!Contents::CPlayerContents::MovePlayerTo(playerId, target, std::move(approve)))
		{
			character.SetMap(this);
			return false;
		}

		// 입장을 마친 플레이어만 넘기므로 여기서는 항상 섹터에 있다.
		LeaveObject(netEntityId);

		m_occupancy.fetch_sub(1);
		return true;
	}

	// 이동 중인 플레이어의 추가 이동을 막는다.
	bool CMap::IsWorldMovePending(PlayerId playerId) const noexcept
	{
		return m_pendingPlayers.contains(playerId);
	}
}
