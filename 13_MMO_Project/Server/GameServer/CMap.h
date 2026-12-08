#pragma once

namespace GameServer
{
	class CMap final : public CPlayerContents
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
		// - 스폰한 플레이어에게 주변에 있는 객체를 하나씩 알린다(NotiSpawn). 아직 섹터에 등록하기 전이라 본인은 들어가지 않는다.
		//   하나라도 송신 큐에 접수되지 않으면 false를 반환한다.
		[[nodiscard]]
		bool SendObjectsInViewTo(PlayerId playerId);
		// - 완료 응답이 송신 큐에 접수된 뒤 호출한다. 스폰 좌표의 섹터에 등록하고 입장 대기를 끝낸 다음,
		//   주변 플레이어에게 이 플레이어의 입장을 알린다(NotiSpawn).
		[[nodiscard]]
		bool ActivatePlayer(PlayerId playerId);

		// 아래 두 함수는 이동 요청 처리에서 호출한다. 담당 워커에서만 호출한다.
		// 요청자에게는 필요하면 NotiMoveSync를 먼저, 그다음 응답을 보낸다. 주변 플레이어에게는 요청자를 빼고 통지한다.
		// 송신 큐에 접수되지 않으면 false를 반환한다.
		// - 목적지를 맵 경계로 잘라 현재 서버 좌표에서 이동을 시작한다. 입장 대기 중이면 거절한다.
		[[nodiscard]]
		bool StartPlayerMove(PlayerId playerId, const Game::SReqMoveStart &request);
		// - 이동 중이면 현재 서버 좌표에서 멈추고 주변에 알린다. 입장 대기 중이면 거절한다.
		[[nodiscard]]
		bool StopPlayerMove(PlayerId playerId, const Game::SReqMoveStop &request);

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
		// ID로 이 맵에 등록된 객체를 찾는다. 없으면 nullptr이다. 반환한 포인터는 부른 자리에서만 쓰고 보관하지 않는다.
		[[nodiscard]]
		CObject 		*FindObject(NetEntityId netEntityId) const;
		// 이 맵에 있는 플레이어의 캐릭터를 찾는다. 없으면 nullptr이다. 입장 대기 중인 플레이어의 캐릭터도 찾는다.
		// 입장을 마쳤는지는 캐릭터가 이 맵을 가리키는지(CObject::GetMap)로 안다. 포인터를 쓰는 조건은 FindObject와 같다.
		[[nodiscard]]
		CCharacter 		*FindCharacter(PlayerId playerId) const;
		// viewer 위치에서 target 위치가 보이는지(target의 섹터가 viewer 섹터의 조회 범위 안인지) 본다. 맵 밖의 좌표는 보이지 않는다.
		[[nodiscard]]
		bool 			IsInView(GameCoreLib::SCoord2D viewer, GameCoreLib::SCoord2D target) const noexcept;

		// 맵이 송신의 단위다. 맵에 있는 객체와 그 매니저는 서버와 섹터를 모르고 아래 두 함수로 보낸다. 담당 워커에서만 호출한다.
		// - 플레이어 한 명에게 보낸다. 연결이 없거나 송신 큐가 받지 않으면 false다.
		[[nodiscard]]
		bool SendToPlayer(PlayerId playerId, const ServerNetworkLib::SendPacketPtr &spPacket);
		// - position이 속한 섹터의 조회 범위에 있는 플레이어들에게 같은 패킷을 보낸다. position이 맵 밖이면 보내지 않는다.
		//   excludedPlayerId는 받지 않을 플레이어다(없으면 빈 값).
		void SendToPlayersInView(GameCoreLib::SCoord2D position, const ServerNetworkLib::SendPacketPtr &spPacket,
			std::optional<PlayerId> excludedPlayerId = std::nullopt);

		void OnPlayerDisconnected(PlayerId playerId) override;
		[[nodiscard]]
		bool MovePlayerTo(PlayerId playerId, CMap &target, WorldMoveApproval &&approve) override;

	private:
		// 프레임 처리 시간을 재서(프로파일 Map.Update) 프레임 간격을 넘으면 slow_map_frame 로그를 남긴다.
		void OnUpdate(std::chrono::milliseconds frameInterval) override;
		void updateFrame(std::chrono::milliseconds frameInterval);

		// 이동 중인 플레이어를 한 스텝씩 움직인다. 섹터가 바뀌면 섹터를 옮기고, 도착하면 로그만 남긴다.
		void updatePlayers(double tickSeconds);
		// 이 맵의 배치 행에서 스포너를 만든다. 생성자에서 한 번 부른다. 구성 전체가 지금 나올 차례로 큐에 들어간다.
		void loadSpawners();
		// 스포너를 한 번씩 갱신한다. 나올 시각이 지난 몬스터를 스포너가 이 맵에 넣는다.
		void updateSpawners();
		// 플레이어를 oldCell에서 newCell로 옮기고 두 조회 범위의 차이로 통지한다(NotiSpawn·NotiDespawn).
		// 이동한 플레이어에게 보내는 통지가 송신 큐에 접수되지 않으면 그 연결을 끊는다. 명단은 뒤따르는 단절 콜백이 정리한다.
		void movePlayerSector(PlayerId playerId, const CCharacter &character, SSectorCell oldCell, SSectorCell newCell);
		// 틱 시작에 받은 인계만 입장 대기로 등록한다. 이후 도착한 인계는 다음 틱에서 처리한다.
		void acceptIncomingPlayers();
		// 입장 대기 기한이 지난 플레이어의 연결을 끊는다. 명단은 뒤따르는 단절 콜백이 정리한다.
		void disconnectExpiredPendingPlayers();
		void acceptWorldMove(PlayerId playerId, CCharacterPtr spCharacter, const WorldMoveApproval &approve);
		// 섹터의 조회 범위에 있는 플레이어를 모아 반환한다.
		// excludedPlayerId를 주면 그 플레이어는 넣지 않는다. 주지 않으면 범위의 모든 플레이어를 넣는다.
		[[nodiscard]]
		PlayerIdVec collectPlayersInView(SSectorCell cell, std::optional<PlayerId> excludedPlayerId = std::nullopt) const;
		// 섹터에서 제거한 객체가 사라졌음을 그 섹터의 조회 범위에 있는 플레이어에게 알린다(NotiDespawn).
		void notifyDespawn(NetEntityId netEntityId, SSectorCell cell);
		// 객체가 이동을 시작했음을 주변 플레이어에게 알린다(NotiMoveStart). 시작점은 객체의 현재 좌표다.
		// excludedPlayerId를 주면 그 플레이어는 받지 않는다. 스스로 이동을 시작한 요청자를 뺄 때 쓴다.
		[[nodiscard]]
		bool notifyMoveStart(const CObject &object, std::optional<PlayerId> excludedPlayerId = std::nullopt);
		// 객체가 현재 좌표에서 멈췄음을 주변 플레이어에게 알린다(NotiMoveStop). excludedPlayerId는 notifyMoveStart와 같다.
		[[nodiscard]]
		bool notifyMoveStop(const CObject &object, std::optional<PlayerId> excludedPlayerId = std::nullopt);
		// 클라이언트가 보고한 좌표가 서버 좌표에서 허용치보다 멀면 요청자에게 서버 좌표를 보낸다(NotiMoveSync).
		// 보낼 필요가 없거나 송신 큐에 접수되면 true를 반환한다.
		[[nodiscard]]
		bool sendMoveSyncIfNeeded(PlayerId playerId, const CCharacter &character, int32 clientXCm, int32 clientYCm);

	private:
		[[nodiscard]]
		bool IsWorldMovePending(PlayerId playerId) const noexcept override;

	private:
		const uint32 							m_mapId;
		const GameCoreLib::SCoord2D 			m_spawnPosition;
		// 생성할 때 받은 맵 행이다. 게임 데이터 테이블은 서버가 끝날 때까지 유지된다.
		const GameData::Server::World::SMapRow 	&m_mapData;
		CMapManager 							&m_mapManager;

		// 이 맵에 배치된 스포너다. loadSpawners()가 한 번에 만들고 이후 크기를 바꾸지 않는다. 몬스터가 자기 스포너의 주소를 든다.
		// 섹터(와 그 안의 몬스터)보다 먼저 선언해 나중에 파괴되게 한다. 몬스터가 살아 있는 동안 스포너가 남는다.
		std::vector<CSpawner> 		m_spawners;
		// 입장이 확정된 객체만 등록한다. 담당 워커만 다룬다.
		CSectorGrid 				m_sectorGrid;

		// 승인만 받은 플레이어는 수신하되 새 이동을 시작하지 않는다. 완료 요청으로 입장이 확정되면 뺀다.
		// 값은 대기가 만료되는 시각이다. 그때까지 완료 요청이 없으면 연결을 끊어 자리를 돌려받는다.
		PendingPlayerUMap 			m_pendingPlayers;

		// 월드 이동 큐와 닫힘 여부를 보호한다.
		std::mutex 					m_worldMoveQueueLock;
		WorldMoveVec 				m_worldMoveQueue;
		bool 						m_isWorldMoveQueueClosed = false;

		// 예약부터 큐·인수 중 배치·로딩·입주까지 같은 한 자리로 센다.
		std::atomic<uint32> 					m_occupancy{0};
		// 담당 워커만 다룬다. 프레임에서 자리가 차 있던 마지막 시각이다.
		std::chrono::steady_clock::time_point 	m_emptySince;
	};
}
