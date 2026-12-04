#pragma once

namespace Game
{
	class CDummyClient;

	// 기능별 봇 행동(이동, 이후 공격 등)의 인터페이스. 봇마다 하나씩 만들어 봇이 소유한다.
	// 봇과 행동은 같은 앱 워커에서만 다루므로 봇별 상태를 행동 객체 안에 락 없이 둔다.
	// 패킷 이벤트는 봇이 공용 GameClient 훅을 받아 그대로 넘긴다. 그 이벤트를 쓰지 않는 행동은 구현하지 않는다.
	class IDummyBehavior
	{
	public:
		virtual ~IDummyBehavior() = default;

		// Ready가 되었을 때 (최초 입장, 재접속 후 재입장)
		virtual void OnReady(CDummyClient &client, TClock::time_point now) noexcept = 0;
		// Ready인 동안 Pump마다
		virtual void OnUpdate(CDummyClient &client, TClock::time_point now) noexcept = 0;
		// Ready에서 벗어날 때 (단절, 재접속, 종료)
		virtual void OnLeave(CDummyClient &client) noexcept = 0;

		virtual void OnMoveStartResponse(CDummyClient &, GameData::EResultCode) noexcept
		{
		}
		virtual void OnSelfMoveSync(CDummyClient &, GameCoreLib::SCoord2D, GameCoreLib::SCoord2D, bool) noexcept
		{
		}
	};
}
