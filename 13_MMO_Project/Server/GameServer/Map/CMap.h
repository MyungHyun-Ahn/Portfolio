#pragma once

namespace GameServer::Map
{
	class CMap final : public Contents::CPlayerContents
	{
	public:
		// 테이블에서 검증한 맵 행으로 생성한다. 섹터 레이아웃은 그 맵의 것을 테이블에서 찾고, 조회 반경은 mapManager에서 읽는다.
		CMap(ContentsRuntimeLib::ContentsInstanceId instanceId, const GameData::Server::World::SMapRow &mapData, CGameServer &server,
			CMapManager &mapManager);
		~CMap() override;

		[[nodiscard]]
		uint32 GetMapId() const noexcept;
		// 정원 미만이면 현재 점유 수를, 만석이면 빈 값을 반환한다.
		[[nodiscard]]
		std::optional<uint32> GetOccupancyIfNotFull() const noexcept;
		// 지표 수집용. 다른 스레드에서 읽으므로 정원 판정과 어긋날 수 있다.
		[[nodiscard]]
		uint32 GetOccupancy() const noexcept;
		// 정원 미만일 때만 한 자리를 잡는다. 잡은 자리는 큐·인수·입주까지 이어지고 퇴장이나 취소에서 돌려준다.
		// CMapManager의 m_mapsRWLock을 쓰기로 잡은 곳에서만 호출한다. 회수 재검사와 새 예약이 같은 락에서 직렬화된다.
		[[nodiscard]]
		bool TryReserveWorldMoveLocked() noexcept;
		void CancelWorldMoveReservation() noexcept;
		// 담당 워커의 프레임에서만 호출한다.
		[[nodiscard]]
		bool IsIdle();

		// 성공하면 예약을 큐로 이어받는다. 실패하면 호출자가 예약을 취소한다.
		[[nodiscard]]
		bool QueueWorldMove(PlayerId playerId, CCharacterPtr &&spCharacter, WorldMoveApproval &&approve);
		void CloseWorldMoveQueue();

		// 아래 세 함수는 완료 요청 처리에서 차례로 호출한다. 담당 워커에서만 호출한다.
		// - 입장 대기 중인 플레이어를 스폰 좌표에 놓고 그 캐릭터를 반환한다. 대기 중이 아니면 빈 값을 반환한다.
		[[nodiscard]]
		CCharacterPtr SpawnPendingPlayer(PlayerId playerId);
		// - SpawnPendingPlayer가 반환한 캐릭터를 넘긴다.
		// - 스폰한 플레이어에게 주변에 있는 객체를 목록으로 알린다(NotiSpawnList). 아직 섹터에 등록하기 전이라 본인은 들어가지 않는다.
		void SendObjectsInViewTo(const Object::Character::CCharacter &character);
		// - 완료 응답이 송신 큐에 접수된 뒤 호출한다. 스폰 좌표의 섹터에 등록하고 입장 대기를 끝낸 다음,
		//   주변 플레이어에게 이 플레이어의 입장을 알린다(NotiSpawn).
		[[nodiscard]]
		bool ActivatePlayer(const CCharacterPtr &spCharacter);

		// 이 맵에 객체를 소환하는 쪽(스포너, 이후 스킬 소환 등)이 부른다. 담당 워커에서만 호출한다.
		// - 객체를 현재 좌표의 섹터에 등록하고 그 섹터의 조회 범위에 있는 플레이어에게 알린다(NotiSpawn). 객체 종류와 무관하다.
		//   아직 등록되지 않은 객체를 넘긴다. 좌표가 맵 밖이면 false다. excludedPlayerId는 통지를 받지 않을 플레이어다(없으면 빈 값).
		//   등록한 객체는 이 맵을 가리킨다(CObject::GetMap).
		[[nodiscard]]
		bool EnterObject(const CObjectPtr &spObject, std::optional<PlayerId> excludedPlayerId);
		// EnterObject의 짝이다. 객체를 섹터에서 빼고 그 섹터의 조회 범위에 있는 플레이어에게 알린다(NotiDespawn). 담당 워커에서만 호출한다.
		// - 등록되지 않은 ID면 아무것도 하지 않는다(입장 대기 중에 끊긴 플레이어).
		// - 객체는 건드리지 않고 ID만 쓴다. 다른 맵으로 넘긴 뒤에도 부를 수 있다.
		//   그래서 객체가 가리키는 맵을 지우는 일(CObject::SetMap)은 부르는 쪽이 객체를 아직 갖고 있을 때 한다.
		void LeaveObject(NetEntityId netEntityId);
		// 플레이어가 아닌 객체(투사체, 몬스터)를 움직인 뒤 부른다. 담당 워커에서만 호출한다.
		// 섹터가 바뀌었으면 섹터를 옮기고, 새로 보게 된 플레이어에게 NotiSpawn, 더 이상 보지 못하는 플레이어에게 NotiDespawn을 보낸다.
		// oldPosition은 움직이기 전 좌표다. 두 좌표 모두 맵 안이어야 한다(목적지를 맵 안으로 정한 이동).
		void UpdateObjectSector(const Object::CObject &object, GameCoreLib::Geometry::SCoord2D oldPosition);
		// 이 맵에 있는 캐릭터를 스폰 좌표로 바로 옮긴다. 담당 워커에서만 호출한다.
		// 보던 플레이어에게는 사라진 것으로(NotiDespawn), 스폰 좌표가 보이는 플레이어에게는 나타난 것으로(NotiSpawn) 알린다.
		// 본인에게는 섹터가 바뀌었을 때 달라진 시야를 목록으로 알린다. 새 좌표는 부르는 쪽이 알린다.
		void MoveToSpawn(Object::Character::CCharacter &character);
		// ID로 이 맵에 등록된 객체를 찾는다. 없으면 nullptr이다. 반환한 포인터는 부른 자리에서만 쓰고 보관하지 않는다.
		[[nodiscard]]
		Object::CObject	*FindObject(NetEntityId netEntityId) const;
		// 이 맵에 있는 플레이어의 캐릭터를 찾는다. 없으면 nullptr이다. 입장 대기 중인 플레이어의 캐릭터도 찾는다.
		// 입장을 마쳤는지는 캐릭터가 이 맵을 가리키는지(CObject::GetMap)로 안다. 캐릭터의 요청 처리 함수가 스스로 확인한다.
		// 포인터를 쓰는 조건은 FindObject와 같다.
		[[nodiscard]]
		Object::Character::CCharacter	*FindCharacter(PlayerId playerId) const;
		// 이 맵의 걸을 수 있는 땅이다. 같은 MapId의 맵이 모두 하나를 함께 읽는다.
		[[nodiscard]]
		const GameCoreLib::Navigation::CNavMesh &GetNavMesh() const noexcept;
		// start에서 direction(길이 1)으로 lengthCm만큼 간 점이다. 맵 경계를 넘으면 그 직선이 경계와 만나는 점에서 자른다.
		// start는 맵 안이어야 한다. 투사체의 목적지를 정할 때 쓴다.
		[[nodiscard]]
		GameCoreLib::Geometry::SCoord2D ClipRayToBounds(GameCoreLib::Geometry::SCoord2D start, GameCoreLib::Geometry::SCoord2D direction,
			double lengthCm) const noexcept;
		// viewer 위치에서 target 위치가 보이는지(target의 섹터가 viewer 섹터의 조회 범위 안인지) 본다. 맵 밖의 좌표는 보이지 않는다.
		[[nodiscard]]
		bool			IsInView(GameCoreLib::Geometry::SCoord2D viewer, GameCoreLib::Geometry::SCoord2D target) const noexcept;
		// 두 좌표가 같은 섹터에 있는지 본다. 맵 밖의 좌표는 어느 섹터에도 없다. 같은 섹터에서 일어난 일을 패킷 하나로 묶어 보낼 때 쓴다.
		[[nodiscard]]
		bool			IsSameSector(GameCoreLib::Geometry::SCoord2D first, GameCoreLib::Geometry::SCoord2D second) const noexcept;
		// position에서 보이는 섹터(조회 범위)에 등록된 객체마다 visit을 부른다. position이 맵 밖이면 아무것도 부르지 않는다.
		// visit 안에서 이 맵에 객체를 넣거나 빼면 안 된다(EnterObject, LeaveObject). 고른 객체는 돌고 난 뒤에 다룬다.
		void			ForEachObjectInView(GameCoreLib::Geometry::SCoord2D position, const ObjectVisitor &visit) const;
		// area에 몸(원)이 걸치는 targetType 객체마다 visit을 부른다. 죽은 객체는 뺀다.
		// targetType은 몸이 있는 종류(CUnit을 상속한 캐릭터, 몬스터)여야 한다.
		// 트리거와 즉발 범위 스킬이 쓴다. 순서는 섹터 순회 순서이고 거리순이 아니다. visit의 조건은 ForEachObjectInView와 같다.
		void			ForEachObjectInArea(const GameCoreLib::Geometry::SShape &area, GameData::EObjectType targetType,
							const ObjectVisitor &visit) const;

		// 맵이 송신의 단위다. 맵에 있는 객체와 그 매니저는 서버와 섹터를 모르고 아래 함수들로 보낸다. 담당 워커에서만 호출한다.
		// - 플레이어 한 명에게 보낸다. 연결이 없거나 송신 큐가 받지 않으면 false다.
		[[nodiscard]]
		bool SendToPlayer(PlayerId playerId, const ServerNetworkLib::SendPacketPtr &spPacket);
		// - position이 속한 섹터의 조회 범위에 있는 플레이어들에게 같은 패킷을 보낸다. position이 맵 밖이면 보내지 않는다.
		//   excludedPlayerId는 받지 않을 플레이어다(없으면 빈 값). 그 섹터에 모인 이동 시작을 먼저 보내, 이동 시작보다 앞서지 않게 한다.
		void SendToPlayersInView(GameCoreLib::Geometry::SCoord2D position, const ServerNetworkLib::SendPacketPtr &spPacket,
			std::optional<PlayerId> excludedPlayerId = std::nullopt);
		// - position이 속한 섹터의 통지 목록이다. 객체는 여기에 더하기만 하고, 보내는 때는 맵이 정한다. position은 맵 안이어야 한다.
		//   이동 시작은 플레이어 패킷 처리가 끝날 때 보낸다. 그 전에 같은 섹터로 다른 통지(정지, 스킬, 제거)가 나가면 그때 먼저 보낸다.
		[[nodiscard]]
		CListPacketManager &GetListPacketManager(GameCoreLib::Geometry::SCoord2D position) noexcept;
		// - cell을 조회 범위에 둔 플레이어 모두에게 같은 패킷을 보낸다. 섹터의 통지 목록(CListPacketManager)이 부른다.
		void SendToSectorViewers(Map::Sector::SSectorCell cell, const ServerNetworkLib::SendPacketPtr &spPacket);

		// 단절 콜백은 프레임 밖에서 온다. ID만 모아 두고 다음 프레임 시작에 뺀다(removeDisconnectedPlayers).
		void OnPlayerDisconnected(PlayerId playerId) override;
		[[nodiscard]]
		bool MovePlayerTo(PlayerId playerId, CMap &target, WorldMoveApproval &&approve) override;

	private:
		// 프레임 처리 시간을 재서(프로파일 Map.Update) 프레임 간격을 넘으면 slow_map_frame 로그를 남긴다.
		void OnUpdate(std::chrono::milliseconds frameInterval) override;
		void updateFrame(std::chrono::milliseconds frameInterval);

		// 활성 섹터의 몬스터를 모은다. 보는 플레이어가 없는 섹터의 몬스터는 갱신하지 않는다.
		// 몬스터가 죽어 맵에서 빠지면 포인터가 끊기므로 모은 프레임 안에서만 쓴다.
		[[nodiscard]]
		MonsterVec collectActiveMonsters() const;
		// 몬스터마다 상태에 맞는 일을 하게 한다(CMonsterAI::UpdateState). 무거운 일(행동)은 한 프레임에 정해진 수(GlobalKey 4)까지만 한다.
		// 오래 기다린 몬스터부터 갱신하므로, 이번에 차례를 받지 못한 몬스터는 다음 프레임에 먼저 받는다. monsters를 그 순서로 정렬한다.
		// tickSeconds는 이번 프레임에 몬스터가 걸을 시간이다(updateMonsters와 같은 값).
		void updateMonsterStates(MonsterVec &monsters, double tickSeconds);
		// 몬스터를 한 스텝씩 움직인다(CMonster::OnUpdate). 행동과 달리 수를 제한하지 않는다.
		// 제한하면 서버의 몬스터가 클라이언트 화면보다 뒤처진다.
		void updateMonsters(const MonsterVec &monsters, double tickSeconds);
		// 이동 중인 플레이어를 한 스텝씩 움직인다. 섹터가 바뀌면 섹터를 옮기고, 도착하면 로그만 남긴다.
		void updatePlayers(double tickSeconds);
		// 몬스터와 플레이어의 스킬을 갱신한다(끝나는 시각이 지난 시전의 발동, 스킬 객체). 이동과 섹터 반영이 모두 끝난 뒤에 부른다.
		// monsters는 이 프레임에 모은 몬스터다(collectActiveMonsters).
		// tickSeconds는 투사체가 한 스텝 움직일 시간이다(플레이어 이동과 같은 프레임 간격).
		void updateSkills(const MonsterVec &monsters, double tickSeconds);
		// 이 맵의 배치 행에서 스포너를 만든다. 생성자에서 한 번 부른다. 구성 전체가 지금 나올 차례로 큐에 들어간다.
		void loadSpawners();
		// 스포너를 한 번씩 갱신한다. 나올 시각이 지난 몬스터를 스포너가 이 맵에 넣는다.
		void updateSpawners();
		// 플레이어를 oldCell에서 newCell로 옮기고 두 조회 범위의 차이로 통지한다.
		// 이동한 플레이어는 여러 객체를 받으므로 목록(NotiDespawnList, NotiSpawnList)으로, 상대 플레이어는 하나만 받으므로 NotiDespawn·NotiSpawn으로 보낸다.
		void movePlayerSector(PlayerId playerId, const Object::Character::CCharacter &character, Map::Sector::SSectorCell oldCell, Map::Sector::SSectorCell newCell);
		// 끊긴 플레이어를 맵에서 빼고 주변에 알린다. 프레임 밖에서 보내면 받는 사람마다 맵 워커가 WSASend를 직접 부르므로 프레임 안에서 한다.
		void removeDisconnectedPlayers();
		// 틱 시작에 받은 인계만 입장 대기로 등록한다. 이후 도착한 인계는 다음 틱에서 처리한다.
		void acceptIncomingPlayers();
		// 입장 대기 기한이 지난 플레이어의 연결을 끊는다. 명단은 단절 콜백을 받은 다음 프레임이 정리한다.
		void disconnectExpiredPendingPlayers();
		void acceptWorldMove(PlayerId playerId, CCharacterPtr spCharacter, const WorldMoveApproval &approve);
		// 섹터의 조회 범위에 있는 플레이어를 모아 반환한다.
		// excludedPlayerId를 주면 그 플레이어는 넣지 않는다. 주지 않으면 범위의 모든 플레이어를 넣는다.
		[[nodiscard]]
		PlayerIdVec collectPlayersInView(Map::Sector::SSectorCell cell, std::optional<PlayerId> excludedPlayerId = std::nullopt) const;
		// cell의 조회 범위에서 exceptCell의 조회 범위를 뺀 섹터의 플레이어를 모아 반환한다.
		// 인자 순서를 바꾸면 섹터를 옮긴 객체를 새로 보게 된 플레이어와 더 이상 못 보게 된 플레이어를 구한다.
		[[nodiscard]]
		PlayerIdVec collectPlayersInViewExcept(Map::Sector::SSectorCell cell, Map::Sector::SSectorCell exceptCell) const;
		// 섹터에서 제거한 객체가 사라졌음을 그 섹터의 조회 범위에 있는 플레이어에게 알린다(NotiDespawn). 그 섹터에 모인 이동 시작을 먼저 보낸다.
		void notifyDespawn(NetEntityId netEntityId, Map::Sector::SSectorCell cell);

	private:
		[[nodiscard]]
		bool IsWorldMovePending(PlayerId playerId) const noexcept override;

	private:
		const uint32 								m_mapId;
		const GameCoreLib::Geometry::SCoord2D		m_spawnPosition;
		// 생성할 때 받은 맵 행이다. 게임 데이터 테이블은 서버가 끝날 때까지 유지된다.
		const GameData::Server::World::SMapRow 		&m_mapData;
		const GameCoreLib::Navigation::CNavMesh 	&m_navMesh;
		CMapManager 								&m_mapManager;

		// 이 맵에 배치된 스포너다. loadSpawners()가 한 번에 만들고 이후 크기를 바꾸지 않는다. 몬스터가 자기 스포너의 주소를 든다.
		// 섹터(와 그 안의 몬스터)보다 먼저 선언해 나중에 파괴되게 한다. 몬스터가 살아 있는 동안 스포너가 남는다.
		std::vector<Spawner::CSpawner> 		m_spawners;
		// 입장이 확정된 객체만 등록한다. 담당 워커만 다룬다.
		Map::Sector::CSectorGrid	m_sectorGrid;

		// 승인만 받은 플레이어는 수신하되 새 이동을 시작하지 않는다. 완료 요청으로 입장이 확정되면 뺀다.
		// 값은 대기가 만료되는 시각이다. 그때까지 완료 요청이 없으면 연결을 끊어 자리를 돌려받는다.
		PendingPlayerUMap 			m_pendingPlayers;
		// 연결이 끊겨 다음 프레임에 뺄 플레이어다. 담당 워커만 다룬다.
		PlayerIdVec 				m_disconnectedPlayerIds;

		// 월드 이동 큐와 닫힘 여부를 보호한다.
		std::mutex 					m_worldMoveQueueLock;
		WorldMoveVec 				m_worldMoveQueue;
		bool 						m_isWorldMoveQueueClosed = false;

		// 예약부터 큐·인수 중 배치·로딩·입주까지 같은 한 자리로 센다.
		std::atomic<uint32> 					m_occupancy{0};
		// 담당 워커만 다룬다. 프레임에서 자리가 차 있던 마지막 시각이다.
		TimePoint 								m_emptySince;
	};
}
