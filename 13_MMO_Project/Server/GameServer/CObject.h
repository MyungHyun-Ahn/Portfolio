#pragma once

namespace GameServer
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
		GameCoreLib::SCoord2D GetPosition() const noexcept;
		// 객체를 소유한 콘텐츠의 워커에서만 호출한다.
		void SetPosition(GameCoreLib::SCoord2D position) noexcept;

		// 이 객체를 처음 보게 된 플레이어에게 보낼 내용을 만든다. 객체 종류마다 자기 타입(S<종류>ObjectData)을 채운다.
		// 객체를 소유한 콘텐츠의 워커에서만 호출한다.
		[[nodiscard]]
		virtual Game::SObjectDataUPtr MakeSpawnData() const = 0;

		// 아래 이동 함수는 객체를 소유한 콘텐츠의 워커에서만 호출한다. 플레이어와 몬스터가 같이 쓴다.
		// - 현재 좌표에서 목적지로 이동을 시작한다. 이동 중이면 목적지만 바꾼다.
		void StartMove(GameCoreLib::SCoord2D destination) noexcept;
		// - 현재 좌표에서 멈춘다.
		void StopMove() noexcept;
		// - 이동 중이면 목적지를, 멈춰 있으면 빈 값을 반환한다.
		[[nodiscard]]
		std::optional<GameCoreLib::SCoord2D> GetDestination() const noexcept;

		// 맵 워커에서 활성 객체의 자기 상태만 갱신한다. 이동 중이면 객체의 이동 속도로 한 스텝 움직이고, 목적지에 닿으면 멈춘다.
		// 파생 타입이 재정의하면 이동을 위해 이 함수를 함께 호출한다.
		virtual void OnUpdate(double tickSeconds) noexcept;

	protected:
		CObject(GameData::EObjectType objectType, GameCoreLib::SCoord2D position) noexcept;

		// 객체 종류마다 이동 속도를 읽는 곳이 다르다. (캐릭터는 기록, 몬스터는 몬스터 데이터)
		[[nodiscard]]
		virtual double getMoveSpeedCmPerSecond() const noexcept = 0;
		// 스폰 내용의 공통 필드(ID, 좌표, 이동 상태)를 채운다. 파생 타입의 MakeSpawnData()에서 호출한다.
		void fillSpawnData(Game::SObjectData &data) const noexcept;

	private:
		const NetEntityId m_netEntityId;
		const GameData::EObjectType m_objectType;
		GameCoreLib::SCoord2D m_position;
		GameCoreLib::CMovementComponent m_movement;
	};
}
