#pragma once

namespace Game
{
	class CDummyClient;

	// 서버 응답·통지를 관찰해 판정하는 검증기 인터페이스(이동, 시야, 이후 공격 등). 봇마다 하나씩 만들어 봇이 소유한다.
	// 봇은 공용 GameClient 훅과 요청 이벤트를 등록된 모든 검증기에 먼저, 행동에 나중에 넘긴다.
	// 검증기는 필요한 이벤트만 구현한다. 실패는 client.Fail로 알리고 집계는 자기 집계 구조체에 쓴다.
	class IDummyValidator
	{
	public:
		virtual ~IDummyValidator() = default;

		// Ready에서 벗어날 때 (단절, 재접속, 종료). 강제 종료 여부는 client.IsAbruptClose()로 본다.
		virtual void OnLeave(CDummyClient &) noexcept
		{
		}
		// 행동이 RequestMove로 이동 요청을 보낸 직후
		virtual void OnMoveRequested(CDummyClient &, TClock::time_point) noexcept
		{
		}
		virtual void OnMoveStartResponse(CDummyClient &, GameData::EResultCode) noexcept
		{
		}
		virtual void OnSelfMoveSync(CDummyClient &, GameCoreLib::SCoord2D, GameCoreLib::SCoord2D, bool) noexcept
		{
		}
	};
}
