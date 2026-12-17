#pragma once

namespace DummyClient::View
{
	// 시야 검증. 서버 시야 통지(입장·퇴장·이동)를 봇·사람·몬스터로 나눠 세고, 보이는 객체 수를 고정 스텝마다 표본으로 뜬다.
	// 보이는 목록과 모순되는 통지는 서버 시야 처리 오류이므로 실패다. 같은 닉네임의 동시 표시는 숫자만 센다.
	// 보이는 봇의 이동 통지마다 시뮬레이션 좌표와 통지 좌표의 거리(관찰자 화면 오차)를 잰다. 한도를 넘는 것은 품질 실패라
	// 시험 모드(TEST_MODE)가 Consistency면 실패로 끝내고, Load면 초과 수만 센다.
	class CViewValidator final : public Interface::IDummyValidator
	{
	public:
		CViewValidator(const Config::SDummyClientConfig &config, SViewStats &stats);

		void OnEvent(CDummyClient &client, const Interface::SDummyEvent &event) noexcept override;

	private:
		void onSpawn(CDummyClient &client, const Interface::SObservedSpawnEvent &event) noexcept;
		void onDespawn(const Interface::SObservedDespawnEvent &event) noexcept;
		void onClear() noexcept;
		void onObservedMove(CDummyClient &client, const Interface::SObservedMoveEvent &event) noexcept;
		void onInconsistency(CDummyClient &client, const Interface::SObservedInconsistencyEvent &event) noexcept;
		[[nodiscard]]
		SViewStats::EObservedKind getObservedKind(const GameClientLib::SObservedObject &object) const noexcept;
		void removeVisible(std::uint64_t id) noexcept;

	private:
		// 시야 구역(m_view), 봇 접두사, 시험 모드를 읽는다.
		const Config::SDummyClientConfig 					&m_config;
		SViewStats 											&m_stats;
		// 공용 퇴장 훅은 객체를 지운 뒤에 불리므로 종류와 닉네임을 입장 때 기록해 둔다. 닉네임은 캐릭터만 넣는다.
		std::unordered_map<std::uint64_t, SViewStats::EObservedKind> 	m_visibleKinds;
		std::unordered_map<std::uint64_t, std::wstring> 	m_visibleNicknames;
		std::unordered_map<std::wstring, std::uint32_t> 	m_visibleCountByNickname;
		SViewStats::TKindCounts 							m_visibleCounts{};
	};
}
