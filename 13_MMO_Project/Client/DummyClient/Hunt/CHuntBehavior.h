#pragma once

namespace DummyClient::Hunt
{
	// 봇 하나의 사냥 시나리오(입력). 시야 안의 살아 있는 몬스터 하나를 무작위로 골라 그 자리까지 걸어간 뒤,
	// 목록에서 가장 짧은 쿨타임 간격으로 스킬을 시도한다. 시도마다 무작위 위치부터 차례로 돌며 처음 보내진 스킬 하나를 쓴다.
	// 대상이 죽어야 새 대상을 찾고, 시야에 몬스터가 없으면 서 있다가 탐색 간격마다 다시 찾는다.
	// 승인·타격·처치는 봇 본체의 공용 훅에서, 이동 응답은 CMoveValidator가 센다.
	class CHuntBehavior final : public Interface::IDummyBehavior
	{
	public:
		CHuntBehavior(const SHuntBehaviorConfig &config, SHuntStats &stats);

		void OnEvent(CDummyClient &client, const Interface::SDummyEvent &event) noexcept override;

	private:
		void onUpdate(CDummyClient &client, TClock::time_point now) noexcept;
		void onSelfArrived(TClock::time_point now) noexcept;
		[[nodiscard]]
		bool pickAndChaseTarget(CDummyClient &client) noexcept;
		void useSkill(CDummyClient &client, const GameClientLib::SObservedObject &target) noexcept;

	private:
		const SHuntBehaviorConfig 	&m_config;
		SHuntStats 					&m_stats;
		const TMilliseconds 		m_skillInterval;		// 목록에서 가장 짧은 쿨타임
		std::minstd_rand 			m_random;
		TClock::time_point 			m_nextSearch{};
		TClock::time_point 			m_nextSkill{};
		std::uint64_t 				m_targetId = 0;			// 0이면 대상 없음
		bool 						m_isChasing = false;	// 대상에게 걸어가는 중 (도착하면 스킬을 쓰기 시작한다)
	};
}
