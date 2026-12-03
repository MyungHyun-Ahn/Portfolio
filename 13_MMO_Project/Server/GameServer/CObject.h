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

		// 맵 워커에서 활성 객체의 자기 상태만 갱신한다.
		virtual void OnUpdate(double tickSeconds) noexcept;

	protected:
		CObject(GameData::EObjectType objectType, GameCoreLib::SCoord2D position) noexcept;

	private:
		const NetEntityId m_netEntityId;
		const GameData::EObjectType m_objectType;
		GameCoreLib::SCoord2D m_position;
	};
}
