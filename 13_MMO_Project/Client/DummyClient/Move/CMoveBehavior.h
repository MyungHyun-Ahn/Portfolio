#pragma once

namespace DummyClient::Move
{
	// 봇 하나의 이동 시나리오(입력). 대기 후 무작위 지점을 클릭하고, 이동 중에는 확률적으로 멈추거나 방향을 바꾼다.
	// 위치 진행은 봇 본체가, 요청 결과 검증은 CMoveValidator가 맡는다.
	class CMoveBehavior final : public Interface::IDummyBehavior
	{
	public:
		CMoveBehavior(const SMoveBehaviorConfig &config, SMoveStats &stats);

		void OnEvent(CDummyClient &client, const Interface::SDummyEvent &event) noexcept override;

	private:
		void onUpdate(CDummyClient &client, TClock::time_point now) noexcept;
		void onSelfArrived(TClock::time_point now) noexcept;
		void startMove(CDummyClient &client, TClock::time_point now) noexcept;
		void stopMove(CDummyClient &client, TClock::time_point now) noexcept;
		void startIdle(TClock::time_point now) noexcept;
		[[nodiscard]]
		DWORD pickBetween(DWORD minValue, DWORD maxValue) noexcept;

	private:
		const SMoveBehaviorConfig 	&m_config;
		SMoveStats 					&m_stats;
		std::minstd_rand 			m_random;
		TClock::time_point 			m_idleUntil{};
		TClock::time_point 			m_nextDecision{};
		bool 						m_isMoving = false;
		bool 						m_hasAnchor = false;	// 입장 뒤 첫 이동의 출발 위치. 반경 이동 기준점
		GameCoreLib::Geometry::SCoord2D	m_anchor{};
	};
}
