#pragma once

namespace GameServer
{
	// 0은 발급하지 않는다. 접속 ID나 저장 캐릭터 ID와 다른 타입이다.
	enum class NetEntityId : std::uint64_t;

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
