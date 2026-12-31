#pragma once

namespace DummyClient::Move
{
	// 이동 요청(시작·정지) 결과 검증. 요청·응답을 1:1로 짝지어 응답 시간을 재고, 거절·짝 없는 응답을 실패로 본다.
	// 죽은 뒤에 받은 거절은 실패가 아니라 따로 센다.
	// Ready에서 벗어날 때 남은 요청은 미응답(강제 종료면 버린 요청)으로 센다. 보정(Sync) 수신·적용·거리도 집계한다.
	class CMoveValidator final : public Interface::IDummyValidator
	{
	public:
		explicit CMoveValidator(SMoveStats &stats);

		void OnEvent(CDummyClient &client, const Interface::SDummyEvent &event) noexcept override;

	private:
		void onLeave(CDummyClient &client) noexcept;
		void onMoveResponse(CDummyClient &client, GameData::EResultCode result, const char *pRejectedReason) noexcept;
		void onSelfMoveSync(const Interface::SSelfMoveSyncEvent &event) noexcept;

	private:
		SMoveStats 						&m_stats;
		// 응답을 기다리는 이동 요청의 송신 시각. 서버는 요청 순서대로 응답하므로 응답마다 앞에서 하나씩 꺼낸다.
		std::deque<TClock::time_point> 	m_pendingSendTimes;
		// 마지막 스킬 요청의 송신 시각. 이동 거절 실패의 detail(스킬 송신 → 이 이동 송신 간격)에 쓴다.
		TClock::time_point 				m_lastSkillSentTime{};
	};
}
