#pragma once

namespace DummyClient::Skill
{
	// 스킬 요청 결과 검증. 요청·응답을 보낸 순서대로 1:1로 짝지어 응답 시간을 재고, 짝 없는 응답과
	// 보낸 요청과 요청 번호·스킬이 다른 응답, 승인받은 적 없는 스킬의 타격을 실패로 본다. 거절은 실패가 아니고 사유별로 센다.
	// Ready에서 벗어날 때 남은 요청은 미응답(강제 종료면 버린 요청)으로 센다. 내가 시전자인 타격·피해·처치도 집계한다.
	class CSkillValidator final : public Interface::IDummyValidator
	{
	public:
		explicit CSkillValidator(SSkillStats &stats);

		void OnEvent(CDummyClient &client, const Interface::SDummyEvent &event) noexcept override;

	private:
		void onLeave(CDummyClient &client) noexcept;
		void onSkillResponse(CDummyClient &client, const Interface::SSkillResponseEvent &event) noexcept;
		void onSkillHit(CDummyClient &client, const Interface::SObservedSkillHitEvent &event) noexcept;

	private:
		SSkillStats 												&m_stats;
		// 응답을 기다리는 스킬 요청(요청 번호, 스킬 ID, 송신 시각). 서버는 요청 순서대로 응답하므로 응답마다 앞에서 하나씩 꺼낸다.
		std::deque<std::tuple<std::uint32_t, std::uint32_t, TClock::time_point>> 	m_pendingSkills;
		// 이 봇이 승인받은 적 있는 스킬. 지속 범위·투사체는 재입장 뒤에도 맞을 수 있으므로 봇이 살아 있는 동안 유지한다.
		std::vector<std::uint32_t> 								m_approvedSkillIds;
		// 타수만큼 오는 체력 0 항목을 처치 하나로 센다.
		std::uint64_t 											m_lastKilledTargetId = 0;
	};
}
