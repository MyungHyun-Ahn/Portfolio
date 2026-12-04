#pragma once

namespace Game
{
	class CDummyClient;
	struct SDummyEvent;

	// 서버 응답·통지를 관찰해 판정하는 검증기 인터페이스(이동, 시야, 이후 공격 등). 봇마다 하나씩 만들어 봇이 소유한다.
	// 봇은 공용 GameClient 훅과 요청 이벤트를 등록된 모든 검증기에 먼저, 행동에 나중에 넘긴다.
	// 검증기는 OnEvent에서 이벤트 종류(EDummyEvent)로 나눠 필요한 것만 처리하고 나머지는 무시한다.
	// 실패는 client.Fail로 알리고 집계는 자기 집계 구조체에 쓴다.
	class IDummyValidator
	{
	public:
		virtual ~IDummyValidator() = default;

		virtual void OnEvent(CDummyClient &client, const SDummyEvent &event) noexcept = 0;
	};
}
