#include "pch.h"
#include "IncludePacketAll.g.h"
#include "IServerPacketHandler.g.h"
#include "ServerPacketSend.g.h"
#include "CPlayerSessionRegistry.h"
#include "CMapManager.h"
#include "CGameServer.h"
#include "IncludeDbAll.h"
#include "GameDataEnums.h"
#include "Server/GameDataAll.g.h"
#include "CObject.h"
#include "CSkillManager.h"
#include "CCharacter.h"
#include "CSpawner.h"
#include "CMonster.h"
#include "CSector.h"
#include "CSectorGrid.h"
#include "CPlayerContents.h"
#include "CMap.h"
#include "GameServerMetrics.h"

namespace GameServer
{
	CMap::CMap(ContentsRuntimeLib::ContentsInstanceId instanceId, const GameData::Server::World::SMapRow &mapData, CGameServer &server,
		CMapManager &mapManager)
		: CPlayerContents(instanceId, server)
		, m_mapId(mapData.GetMapId())
		, m_spawnPosition{static_cast<double>(mapData.GetSpawnXCm()), static_cast<double>(mapData.GetSpawnYCm())}
		, m_mapData(mapData)
		, m_mapManager(mapManager)
		, m_sectorGrid(*GameData::Server::World::CMapTable::FindSectorLayout(mapData.GetMapId()), mapManager.GetSectorViewRadius())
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
		if (m_isWorldMoveQueueClosed || !approve)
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
		// 1. 인계 큐 수령: 틱 시작에 받은 캐릭터를 명단에 넣고 입장 대기로 둔다. 대기 기한이 지난 플레이어는 연결을 끊는다.
		acceptIncomingPlayers();
		disconnectExpiredPendingPlayers();

		// 2. 플레이어 패킷 처리: 입장 확정(스폰, 섹터 등록)과 맵 인계(섹터 제거)는 처리하는 그 자리에서 반영한다.
		CPlayerContents::OnUpdate(frameInterval);

		// 3. 플레이어 Update: 이동 한 스텝과 섹터 이동.
		updatePlayers(std::chrono::duration<double>(frameInterval).count());

		// 4. 활성 섹터의 몬스터 AI와 이동. (미구현)

		// 5. 몬스터 생성과 소멸 반영. 생성은 스포너가 맡는다. (소멸은 미구현)
		updateSpawners();

		// 6. 최종 명단으로 주변 조회와 통지 발행. (미구현)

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

	void CMap::updatePlayers(double tickSeconds)
	{
		for (const auto &[playerId, spCharacter] : m_players)
		{
			// 입장 대기 중인 플레이어는 이동 요청이 거절되어 목적지가 없으므로 움직이지 않는다.
			const bool wasMoving = spCharacter && spCharacter->GetDestination().has_value();
			if (!wasMoving)
			{
				continue;
			}

			// 목적지가 맵 경계로 잘려 있으므로 스텝 전후 좌표 모두 맵 안이다.
			const auto oldCell = m_sectorGrid.FindCell(spCharacter->GetPosition());
			spCharacter->OnUpdate(tickSeconds);
			const auto newCell = m_sectorGrid.FindCell(spCharacter->GetPosition());
			if (oldCell && newCell && (oldCell->m_x != newCell->m_x || oldCell->m_y != newCell->m_y))
			{
				movePlayerSector(playerId, *spCharacter, *oldCell, *newCell);
			}

			// 도착은 통지하지 않는다. 받는 쪽도 시작점·목적지·속도로 같은 곳에서 멈춘다.
			if (!spCharacter->GetDestination())
			{
				const auto position = spCharacter->GetPosition();
				MHLib::utils::g_pLogger->WriteLog(MHLib::utils::ELogLevel::Debug, L"GameServer", 0, std::source_location::current(),
					L"event=move_arrived player_id=%llu net_entity_id=%llu x_cm=%d y_cm=%d | 목적지에 도착했습니다.",
					static_cast<uint64>(playerId), static_cast<uint64>(spCharacter->GetNetEntityId()),
					GameCoreLib::RoundToCm(position.m_xCm), GameCoreLib::RoundToCm(position.m_yCm));
			}
		}
	}

	void CMap::movePlayerSector(PlayerId playerId, const CCharacter &character, SSectorCell oldCell, SSectorCell newCell)
	{
		const auto netEntityId = character.GetNetEntityId();
		m_sectorGrid.MoveObject(netEntityId, newCell);
		MHLib::utils::g_pLogger->WriteLog(MHLib::utils::ELogLevel::Debug, L"GameServer", 0, std::source_location::current(),
			L"event=sector_moved player_id=%llu net_entity_id=%llu from_x=%u from_y=%u to_x=%u to_y=%u | 섹터를 옮겼습니다.",
			static_cast<uint64>(playerId), static_cast<uint64>(netEntityId), oldCell.m_x, oldCell.m_y, newCell.m_x, newCell.m_y);

		// 이동한 플레이어 자신은 건너뛴다. 조회 반경보다 멀리 건너뛰면 새 범위에 자기 섹터가 들어간다.
		// 상대 객체마다 이동한 플레이어에게 보내고, 상대가 플레이어면 받을 명단에 모아 이동한 쪽의 통지를 한 번에 보낸다.
		bool isAllSent = true;
		PlayerIdVec leavingPlayerIds;
		m_sectorGrid.ForEachObjectInViewExcept(oldCell, newCell, [&](const CObject &object)
		{
			if (object.GetNetEntityId() == netEntityId)
			{
				return;
			}

			const auto objectId = static_cast<uint64>(object.GetNetEntityId());
			isAllSent = isAllSent && m_server.SendPacketToPlayer(playerId, Game::MakePacketNotiDespawn(objectId));
			if (object.GetObjectType() == GameData::EObjectType::Character)
			{
				leavingPlayerIds.push_back(static_cast<const CCharacter &>(object).GetPlayerId());
			}
		});
		if (!leavingPlayerIds.empty())
		{
			m_server.SendPacketToPlayers(leavingPlayerIds, Game::MakePacketNotiDespawn(static_cast<uint64>(netEntityId)));
		}

		PlayerIdVec enteringPlayerIds;
		m_sectorGrid.ForEachObjectInViewExcept(newCell, oldCell, [&](const CObject &object)
		{
			if (object.GetNetEntityId() == netEntityId)
			{
				return;
			}

			isAllSent = isAllSent && m_server.SendPacketToPlayer(playerId, Game::MakePacketNotiSpawn(object.MakeSpawnData()));
			if (object.GetObjectType() == GameData::EObjectType::Character)
			{
				enteringPlayerIds.push_back(static_cast<const CCharacter &>(object).GetPlayerId());
			}
		});
		// 이동 중이므로 목적지가 함께 간다. 받는 쪽은 이어서 시뮬레이션한다.
		if (!enteringPlayerIds.empty())
		{
			m_server.SendPacketToPlayers(enteringPlayerIds, Game::MakePacketNotiSpawn(character.MakeSpawnData()));
		}

		// 한 번 실패하면 남은 통지는 이동한 플레이어에게 보내지 않는다. 화면이 서버와 어긋난 채로 남으므로 연결을 끊는다.
		// 섹터에는 새 섹터로 등록돼 있으므로, 단절 콜백이 새 범위의 플레이어에게 퇴장을 알린다.
		if (!isAllSent && m_server.DisconnectPlayer(playerId))
		{
			MHLib::utils::g_pLogger->WriteLog(MHLib::utils::ELogLevel::Info, L"GameServer", 0, std::source_location::current(),
				L"event=sector_move_send_failed player_id=%llu instance_id=%llu | 섹터 이동 통지를 보내지 못해 연결을 끊습니다.",
				static_cast<uint64>(playerId), static_cast<uint64>(GetInstanceId()));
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

			// 여기서 명단을 고치지 않는다. 연결을 끊으면 단절 콜백이 프레임 사이에 대기 표시·캐릭터·점유를 정리한다.
			// 콜백이 실행되기 전에 다시 검사되면 세션이 이미 없어 false가 나오고 로그는 한 번만 남는다.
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

		// 입장 대기 기한은 서버 시작 때 CGlobalKeyTable::Validate()가 존재를 확인한 값이다.
		const std::chrono::seconds worldEntryTimeout(*GameData::Server::Global::CGlobalKeyTable::FindWorldEntryTimeoutSeconds());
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

		const auto player = m_players.find(playerId);
		if (player == m_players.end() || !player->second)
		{
			return nullptr;
		}

		// 이동 중에 다른 맵에서 넘어왔다면 이전 맵의 목적지로 걷지 않도록 멈춘 뒤 스폰 좌표에 놓는다.
		player->second->StopMove();
		player->second->SetPosition(m_spawnPosition);
		return player->second;
	}

	bool CMap::SendObjectsInViewTo(PlayerId playerId)
	{
		const auto player = m_players.find(playerId);
		if (player == m_players.end() || !player->second)
		{
			return false;
		}

		const auto cell = m_sectorGrid.FindCell(player->second->GetPosition());
		if (!cell)
		{
			return false;
		}

		// 한 번 실패하면 남은 객체는 보내지 않는다. 호출부가 이 연결을 끊는다.
		bool isAllSent = true;
		m_sectorGrid.ForEachObjectInView(*cell, [this, playerId, &isAllSent](const CObject &object)
		{
			isAllSent = isAllSent && m_server.SendPacketToPlayer(playerId, Game::MakePacketNotiSpawn(object.MakeSpawnData()));
		});
		return isAllSent;
	}

	bool CMap::ActivatePlayer(PlayerId playerId)
	{
		const auto player = m_players.find(playerId);
		if (player == m_players.end() || !player->second || !m_pendingPlayers.contains(playerId))
		{
			return false;
		}

		// 본인은 완료 응답으로 자기 값을 받으므로 스폰 통지에서 뺀다.
		if (!EnterObject(player->second, playerId))
		{
			return false;
		}

		m_pendingPlayers.erase(playerId);
		return true;
	}

	bool CMap::StartPlayerMove(PlayerId playerId, const Game::SReqMoveStart &request)
	{
		const auto player = m_players.find(playerId);
		if (player == m_players.end() || !player->second)
		{
			return false;
		}

		// 입장 대기 중에는 움직이지 않는다. 클라이언트는 입장 완료 전에 입력을 잠그므로 정상 흐름에서는 오지 않는다.
		if (m_pendingPlayers.contains(playerId))
		{
			return m_server.SendPacketToPlayer(playerId, Game::MakePacketResMoveStart(GameData::EResultCode::Rejected));
		}

		// 1. 목적지를 맵 경계로 잘라 현재 서버 좌표에서 출발한다. 클라이언트도 같은 경계로 잘라 같은 목적지로 간다.
		auto &character = *player->second;
		const auto destXCm = std::clamp(request.m_destXCm, m_mapData.GetMinXCm(), m_mapData.GetMaxXCm());
		const auto destYCm = std::clamp(request.m_destYCm, m_mapData.GetMinYCm(), m_mapData.GetMaxYCm());
		character.StartMove({static_cast<double>(destXCm), static_cast<double>(destYCm)});

		// 2. 필요하면 보정을 응답보다 먼저 보낸다.
		if (!sendMoveSyncIfNeeded(playerId, character, request.m_clientXCm, request.m_clientYCm))
		{
			return false;
		}

		// 3. 요청자에게 응답을 보낸다.
		if (!m_server.SendPacketToPlayer(playerId, Game::MakePacketResMoveStart(GameData::EResultCode::Success)))
		{
			return false;
		}

		// 4. 주변 플레이어에게 시작점과 목적지를 알린다. 요청자는 이미 움직이고 있으므로 뺀다.
		return notifyMoveStart(character, playerId);
	}

	bool CMap::StopPlayerMove(PlayerId playerId, const Game::SReqMoveStop &request)
	{
		const auto player = m_players.find(playerId);
		if (player == m_players.end() || !player->second)
		{
			return false;
		}

		// 입장 대기 중에는 움직이지 않는다.
		if (m_pendingPlayers.contains(playerId))
		{
			return m_server.SendPacketToPlayer(playerId, Game::MakePacketResMoveStop(GameData::EResultCode::Rejected));
		}

		// 1. 이동 중이었을 때만 현재 서버 좌표에서 멈추고 주변 플레이어에게 알린다. 요청자는 이미 멈췄으므로 뺀다.
		auto &character = *player->second;
		if (character.GetDestination())
		{
			character.StopMove();
			if (!notifyMoveStop(character, playerId))
			{
				return false;
			}
		}

		// 2. 필요하면 보정을 응답보다 먼저 보낸다.
		if (!sendMoveSyncIfNeeded(playerId, character, request.m_clientXCm, request.m_clientYCm))
		{
			return false;
		}

		// 3. 요청자에게 응답을 보낸다.
		return m_server.SendPacketToPlayer(playerId, Game::MakePacketResMoveStop(GameData::EResultCode::Success));
	}

	bool CMap::notifyMoveStart(const CObject &object, std::optional<PlayerId> excludedPlayerId)
	{
		const auto start = object.GetPosition();
		const auto destination = object.GetDestination();
		const auto cell = m_sectorGrid.FindCell(start);
		if (!destination || !cell)
		{
			return false;
		}

		const auto receivers = collectPlayersInView(*cell, excludedPlayerId);
		if (receivers.empty())
		{
			return true;
		}

		m_server.SendPacketToPlayers(receivers, Game::MakePacketNotiMoveStart(static_cast<uint64>(object.GetNetEntityId()),
			GameCoreLib::RoundToCm(start.m_xCm), GameCoreLib::RoundToCm(start.m_yCm),
			GameCoreLib::RoundToCm(destination->m_xCm), GameCoreLib::RoundToCm(destination->m_yCm)));
		return true;
	}

	bool CMap::notifyMoveStop(const CObject &object, std::optional<PlayerId> excludedPlayerId)
	{
		const auto position = object.GetPosition();
		const auto cell = m_sectorGrid.FindCell(position);
		if (!cell)
		{
			return false;
		}

		const auto receivers = collectPlayersInView(*cell, excludedPlayerId);
		if (receivers.empty())
		{
			return true;
		}

		m_server.SendPacketToPlayers(receivers, Game::MakePacketNotiMoveStop(static_cast<uint64>(object.GetNetEntityId()),
			GameCoreLib::RoundToCm(position.m_xCm), GameCoreLib::RoundToCm(position.m_yCm)));
		return true;
	}

	bool CMap::sendMoveSyncIfNeeded(PlayerId playerId, const CCharacter &character, int32 clientXCm, int32 clientYCm)
	{
		// 허용치는 서버 시작 때 CGameCheckKeyTable::Validate()가 존재를 확인한 값이다. 거리가 허용치보다 클 때만 보정한다.
		const auto toleranceCm = static_cast<double>(*GameData::Server::GameCheck::CGameCheckKeyTable::FindMoveToleranceCm());
		const auto position = character.GetPosition();
		const auto distanceCm = std::hypot(position.m_xCm - clientXCm, position.m_yCm - clientYCm);
		if (distanceCm <= toleranceCm)
		{
			return true;
		}

		return m_server.SendPacketToPlayer(playerId, Game::MakePacketNotiMoveSync(static_cast<uint64>(character.GetNetEntityId()),
			GameCoreLib::RoundToCm(position.m_xCm), GameCoreLib::RoundToCm(position.m_yCm)));
	}

	PlayerIdVec CMap::collectPlayersInView(SSectorCell cell, std::optional<PlayerId> excludedPlayerId) const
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
				GameCoreLib::SCoord2D{static_cast<double>(pPlacement->GetXCm()), static_cast<double>(pPlacement->GetYCm())},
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

	CObject *CMap::FindObject(NetEntityId netEntityId) const
	{
		return m_sectorGrid.FindObject(netEntityId);
	}

	CCharacter *CMap::FindCharacter(PlayerId playerId) const
	{
		const auto player = m_players.find(playerId);
		return player != m_players.end() ? player->second.get() : nullptr;
	}

	bool CMap::IsInView(GameCoreLib::SCoord2D viewer, GameCoreLib::SCoord2D target) const noexcept
	{
		return m_sectorGrid.IsInView(viewer, target);
	}

	bool CMap::SendToPlayer(PlayerId playerId, const ServerNetworkLib::SendPacketPtr &spPacket)
	{
		return m_server.SendPacketToPlayer(playerId, spPacket);
	}

	void CMap::SendToPlayersInView(GameCoreLib::SCoord2D position, const ServerNetworkLib::SendPacketPtr &spPacket,
		std::optional<PlayerId> excludedPlayerId)
	{
		const auto cell = m_sectorGrid.FindCell(position);
		if (!cell)
		{
			return;
		}

		const auto receivers = collectPlayersInView(*cell, excludedPlayerId);
		if (!receivers.empty())
		{
			m_server.SendPacketToPlayers(receivers, spPacket);
		}
	}

	void CMap::notifyDespawn(NetEntityId netEntityId, SSectorCell cell)
	{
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
		const auto player = m_players.find(playerId);
		if (player != m_players.end() && player->second)
		{
			// 입장 대기 중이었다면 섹터에 등록된 적이 없어 빈 값이 정상이고, 공개된 적이 없으므로 퇴장도 알리지 않는다.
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

	bool CMap::MovePlayerTo(PlayerId playerId, CMap &target, WorldMoveApproval &&approve)
	{
		// 접수 뒤에는 캐릭터가 대상 워커의 것이다. 섹터에서 지울 ID를 접수 전에 잡아 두고, 캐릭터가 가리키는 맵도 접수 전에 지운다.
		// 접수가 거절되면 캐릭터가 이 맵에 남으므로 다시 가리키게 한다.
		const auto player = m_players.find(playerId);
		CCharacter *const pCharacter = player != m_players.end() ? player->second.get() : nullptr;
		const auto netEntityId = pCharacter != nullptr ? pCharacter->GetNetEntityId() : NetEntityId{};
		if (pCharacter != nullptr)
		{
			pCharacter->SetMap(nullptr);
		}
		if (!CPlayerContents::MovePlayerTo(playerId, target, std::move(approve)))
		{
			if (pCharacter != nullptr)
			{
				pCharacter->SetMap(this);
			}
			return false;
		}

		// 입장을 마친 플레이어만 이동 요청이 통과하므로 여기서는 항상 섹터에 있다.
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
