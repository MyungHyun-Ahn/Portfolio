#pragma once

namespace DummyClient::Hunt
{
	// 봇 하나의 사냥 시나리오(입력). 시야 안의 살아 있는 몬스터 하나를 무작위로 골라 그 자리로 걸어간다.
	// - 대상이 움직여 목적지에 가도 닿지 않게 되면, 대상의 지금 자리로 목적지를 다시 잡는다.
	// - 대상이 닿는 거리에 있으면 걷는 중이어도 목록에서 가장 짧은 쿨타임 간격으로 스킬을 시도한다.
	//   시도마다 무작위 위치부터 차례로 돌며 처음 보내진 스킬 하나를 쓴다. 이동 잠금이 있는 스킬이면 쓰는 순간 그 자리에 선다.
	// 대상이 죽어야 새 대상을 찾고, 시야에 몬스터가 없으면 서 있다가 탐색 간격마다 다시 찾는다.
	// 승인·타격·처치는 봇 본체의 공용 훅에서, 이동 응답은 CMoveValidator가 센다.
	class CHuntBehavior final : public Interface::IDummyBehavior
	{
	public:
		CHuntBehavior(const SHuntBehaviorConfig &config, SHuntStats &stats);

		void OnEvent(CDummyClient &client, const Interface::SDummyEvent &event) noexcept override;

	private:
		void onUpdate(CDummyClient &client, TClock::time_point now) noexcept;
		void pickTarget(CDummyClient &client, TClock::time_point now) noexcept;
		void followTarget(CDummyClient &client, const GameClientLib::SObservedObject &target) noexcept;
		void useSkill(CDummyClient &client, const GameClientLib::SObservedObject &target) noexcept;

	private:
		const SHuntBehaviorConfig 	&m_config;
		SHuntStats 					&m_stats;
		const TMilliseconds 		m_skillInterval;		// 목록에서 가장 짧은 쿨타임
		const double 				m_reachCm;				// 목록에서 가장 짧은 닿는 거리. 이 안이면 어느 스킬이든 닿는다
		std::minstd_rand 			m_random;
		TClock::time_point 			m_nextSearch{};
		TClock::time_point 			m_nextSkill{};
		std::uint64_t 				m_targetId = 0;			// 0이면 대상 없음
	};
}
