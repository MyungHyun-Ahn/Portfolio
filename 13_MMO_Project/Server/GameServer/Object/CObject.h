#pragma once

namespace GameServer::Object
{
	class CObject
	{
	public:
		virtual ~CObject();
		CObject(const CObject &) = delete;
		CObject &operator=(const CObject &) = delete;

		[[nodiscard]]
		NetEntityId GetNetEntityId() const noexcept;
		[[nodiscard]]
		GameData::EObjectType GetObjectType() const noexcept;
		[[nodiscard]]
		GameCoreLib::Geometry::SCoord2D GetPosition() const noexcept;
		// 객체를 소유한 콘텐츠의 워커에서만 호출한다.
		void SetPosition(GameCoreLib::Geometry::SCoord2D position) noexcept;
		// 판정에서 이 객체를 이 반지름의 원으로 본다. 객체 종류마다 읽는 곳이 다르다. (캐릭터는 CharacterBaseStats 표, 몬스터는 Monster 표)
		// 몸은 원으로 한정한다. 판정은 범위 모양 대 원(OverlapsCircle)뿐이다. 원이 아닌 몸(큰 보스, 벽, 투사체끼리 충돌)이 생기면
		// 반지름 대신 모양을 반환하게 바꾸고 모양 대 모양 판정을 더한다.
		// 기본은 몸이 없다(0). 감지하는 쪽(스킬 객체)은 자기 크기를 판정 모양에 담으므로 재정의하지 않는다.
		[[nodiscard]]
		virtual uint32 	GetBodyRadiusCm() const noexcept;
		// 트리거와 범위 판정에 걸릴 수 있는 상태다. 기본은 걸리지 않는다.
		// 감지되는 종류(캐릭터, 몬스터)는 GetBodyRadiusCm과 함께 재정의한다. 잊으면 그 종류가 아예 걸리지 않아 바로 드러난다.
		// 감지되는 종류를 더하면 그 종류의 가장 큰 몸 반지름도 GameData::Server::GetMaxBodyRadiusCm에 더한다.
		[[nodiscard]]
		virtual bool 	CanBeDetected() const noexcept;

		// 이 객체를 처음 보게 된 플레이어에게 보낼 내용을 만든다. 객체 종류마다 자기 타입(S<종류>ObjectData)을 채운다.
		// 객체를 소유한 콘텐츠의 워커에서만 호출한다.
		[[nodiscard]]
		virtual Game::SObjectDataUPtr MakeSpawnData() const = 0;

		// 아래 이동 함수는 객체를 소유한 콘텐츠의 워커에서만 호출한다. 움직이는 객체(지금은 캐릭터와 투사체)가 쓴다.
		// - 현재 좌표에서 목적지로 이동을 시작한다. 이동 중이면 목적지만 바꾼다.
		void StartMove(GameCoreLib::Geometry::SCoord2D destination) noexcept;
		// - via를 거쳐 목적지로 간다. 아직 지나지 않은 거쳐 갈 점은 그대로 두고 그 뒤에 잇는다.
		void StartMoveVia(GameCoreLib::Geometry::SCoord2D via, GameCoreLib::Geometry::SCoord2D destination) noexcept;
		// - 현재 좌표에서 멈춘다.
		void StopMove() noexcept;
		// - 이동 중이면 목적지를, 멈춰 있으면 빈 값을 반환한다.
		[[nodiscard]]
		std::optional<GameCoreLib::Geometry::SCoord2D> GetDestination() const noexcept;

		// 이 객체가 지금 등록된 맵이다. 어느 맵에도 없으면(입장 대기, 맵 이동 대기) nullptr이다.
		[[nodiscard]]
		Map::CMap *GetMap() const noexcept;
		// 맵의 입장·퇴장 경로(CMap::EnterObject, removeDisconnectedPlayers, MovePlayerTo)만 부른다.
		void SetMap(Map::CMap *pMap) noexcept;

		// 맵 워커에서 활성 객체의 자기 상태만 갱신한다. 이동 중이면 객체의 이동 속도로 한 스텝 움직이고, 목적지에 닿으면 멈춘다.
		// 파생 타입이 재정의하면 이동을 위해 이 함수를 함께 호출한다.
		virtual void OnUpdate(double tickSeconds) noexcept;

	protected:
		CObject(GameData::EObjectType objectType, GameCoreLib::Geometry::SCoord2D position) noexcept;

		// 아래 두 함수는 이 객체의 이동 상태가 바뀐 것을 이 객체를 보는 플레이어들에게 알린다. 맵에 등록된 객체만 부른다.
		// - start에서 destination으로 이동을 시작했다(NotiMoveStartList). start는 새 목적지로 방향을 바꾸는 자리라 현재 좌표보다 앞일 수 있다.
		//   받는 쪽은 start까지 걸어간 뒤 목적지로 간다. 바로 보내지 않고 맵이 섹터마다 모아 보낸다.
		//   모두가 같은 패킷을 받으므로 이동한 플레이어 본인도 받는다. 클라이언트는 자기 이동을 건너뛴다.
		void notifyMoveStart(GameCoreLib::Geometry::SCoord2D start, GameCoreLib::Geometry::SCoord2D destination) const;
		// - 현재 좌표에서 멈췄다(NotiMoveStop). excludedPlayerId를 주면 그 플레이어는 받지 않는다. 보정이나 스킬 응답으로 따로 아는 본인을 뺄 때 쓴다.
		void notifyMoveStop(std::optional<PlayerId> excludedPlayerId = std::nullopt) const;

		[[nodiscard]]
		const GameCoreLib::Movement::CMovementComponent &getMovement() const noexcept;
		// 객체 종류마다 이동 속도를 읽는 곳이 다르다. (캐릭터는 기록, 투사체는 Skill 표, 움직이지 않는 객체는 0)
		[[nodiscard]]
		virtual double getMoveSpeedCmPerSecond() const noexcept = 0;
		// 스폰 내용의 공통 필드(ID, 좌표, 이동 상태)를 채운다. 파생 타입의 MakeSpawnData()에서 호출한다.
		void fillSpawnData(Game::SObjectData &data) const noexcept;

	private:
		const NetEntityId m_netEntityId;
		const GameData::EObjectType m_objectType;
		GameCoreLib::Geometry::SCoord2D m_position;
		GameCoreLib::Movement::CMovementComponent m_movement;
		// 일반 포인터로 드는 이유: 포인터가 있으면 그 맵은 반드시 살아 있다.
		// - 맵에 등록된 동안에는 맵이 이 객체를 들고 있어서(섹터 목록, 플레이어 목록) 맵이 먼저 사라질 수 없다.
		// - 넣고 지우는 곳은 맵의 입장·퇴장 경로뿐이다. 다른 맵으로 넘길 때는 넘기기 전에 지운다.
		// - 객체는 자기 맵의 워커에서만 갱신되므로 다른 스레드가 이 포인터로 맵에 닿지 않는다.
		// weak_ptr을 쓰지 않는 이유: 맵이 먼저 파괴되는 경우는 위 구조에서 생기지 않는다. 생길 수 있는 실수는
		// 나올 때 지우지 않아 이전 맵을 가리키는 것인데, 이전 맵이 살아 있어 weak_ptr로도 잡히지 않는다.
		Map::CMap *m_pMap{};
	};
}
