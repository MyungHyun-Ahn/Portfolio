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
