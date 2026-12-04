#pragma once

namespace Game
{
	// 이동 요청 결과 검증. 요청·응답을 1:1로 짝지어 응답 시간을 재고, 거절·짝 없는 응답을 실패로 본다.
	// Ready에서 벗어날 때 남은 요청은 미응답(강제 종료면 버린 요청)으로 센다. 보정(Sync) 수신·적용·거리도 집계한다.
	class CMoveValidator final : public IDummyValidator
	{
	public:
		explicit CMoveValidator(SMoveStats &stats);

		void OnLeave(CDummyClient &client) noexcept override;
		void OnMoveRequested(CDummyClient &client, TClock::time_point now) noexcept override;
		void OnMoveStartResponse(CDummyClient &client, GameData::EResultCode result) noexcept override;
		void OnSelfMoveSync(CDummyClient &client, GameCoreLib::SCoord2D before, GameCoreLib::SCoord2D synced,
			bool isApplied) noexcept override;

	private:
		SMoveStats 						&m_stats;
		// 응답을 기다리는 이동 요청의 송신 시각. 서버는 요청 순서대로 응답하므로 응답마다 앞에서 하나씩 꺼낸다.
		std::deque<TClock::time_point> 	m_pendingSendTimes;
	};
}
