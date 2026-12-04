#pragma once

namespace Game
{
	class CDummyClient;

	// 기능별 봇 행동(이동, 이후 공격 등)의 인터페이스. 무엇을 언제 요청할지만 정한다(입력).
	// 위치 진행은 봇 본체가, 응답·통지 판정은 검증기(IDummyValidator)가 맡는다.
	// 봇마다 하나씩 만들어 봇이 소유하며, 같은 앱 워커에서만 다루므로 봇별 상태를 락 없이 둔다.
	class IDummyBehavior
	{
	public:
		virtual ~IDummyBehavior() = default;

		// Ready가 되었을 때 (최초 입장, 재접속 후 재입장)
		virtual void OnReady(CDummyClient &client, TClock::time_point now) noexcept = 0;
		// Ready인 동안 Pump마다. 새 요청은 client.CanStartAction()이 true일 때만 보낸다.
		virtual void OnUpdate(CDummyClient &client, TClock::time_point now) noexcept = 0;
		// Ready에서 벗어날 때 (단절, 재접속, 종료)
		virtual void OnLeave(CDummyClient &client) noexcept = 0;

		// 본체의 고정 스텝에서 자기 이동이 목적지에 도착했을 때
		virtual void OnSelfArrived(CDummyClient &, TClock::time_point) noexcept
		{
		}
	};
}
