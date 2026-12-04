#pragma once

namespace Game
{
	// 봇 하나의 이동 행동. 자기 이동과 주변 객체 이동을 고정 스텝으로 진행하고, 대기·이동·방향 전환을 정한다.
	class CMoveBehavior final : public IDummyBehavior
	{
	public:
		CMoveBehavior(const SMoveBehaviorConfig &config, DWORD moveTickMilliseconds, SMoveStats &stats);

		void OnReady(CDummyClient &client, TClock::time_point now) noexcept override;
		void OnUpdate(CDummyClient &client, TClock::time_point now) noexcept override;
		void OnLeave(CDummyClient &client) noexcept override;
		void OnMoveStartResponse(CDummyClient &client, GameData::EResultCode result) noexcept override;
		void OnSelfMoveSync(CDummyClient &client, GameCoreLib::SCoord2D before, GameCoreLib::SCoord2D synced,
			bool isApplied) noexcept override;

	private:
		void stepMovement(CDummyClient &client, TClock::time_point now) noexcept;
		void startMove(CDummyClient &client, TClock::time_point now) noexcept;
		void startIdle(TClock::time_point now) noexcept;
		[[nodiscard]]
		DWORD pickBetween(DWORD minValue, DWORD maxValue) noexcept;

	private:
		const SMoveBehaviorConfig 	&m_config;
		SMoveStats 					&m_stats;
		const TClock::duration 		m_moveTick;
		std::minstd_rand 			m_random;
		TClock::time_point 			m_lastStepTime{};
		TClock::duration 			m_unsteppedTime{};
		TClock::time_point 			m_idleUntil{};
		TClock::time_point 			m_nextDecision{};
		bool 						m_isMoving = false;
		// 응답을 기다리는 이동 요청의 송신 시각. 서버는 요청 순서대로 응답하므로 응답마다 앞에서 하나씩 꺼낸다.
		std::deque<TClock::time_point> 	m_pendingSendTimes;
	};
}
