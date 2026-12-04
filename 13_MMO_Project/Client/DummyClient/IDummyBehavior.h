#pragma once

namespace Game
{
	class CDummyClient;
	struct SDummyEvent;

	// 기능별 봇 행동(이동, 이후 공격 등)의 인터페이스. 무엇을 언제 요청할지만 정한다(입력).
	// 위치 진행은 봇 본체가, 응답·통지 판정은 검증기(IDummyValidator)가 맡는다.
	// 봇마다 하나씩 만들어 봇이 소유하며, 같은 앱 워커에서만 다루므로 봇별 상태를 락 없이 둔다.
	// 본체는 Ready·Update·SelfArrived·Leave 이벤트를 넘긴다. 행동은 이벤트 종류(EDummyEvent)로 나눠 필요한 것만 처리한다.
	// Update에서 새 요청은 client.CanStartAction()이 true일 때만 보낸다.
	class IDummyBehavior
	{
	public:
		virtual ~IDummyBehavior() = default;

		virtual void OnEvent(CDummyClient &client, const SDummyEvent &event) noexcept = 0;
	};
}
