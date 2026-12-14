#pragma once

namespace DummyClient::Hunt
{
	// 사냥 스킬 하나의 집계. 어느 스킬이 실제로 쓰이고 맞았는지(지속 범위의 틱, 투사체 포함)를 본다.
	struct SHuntSkillStats
	{
		UINT64 m_requested = 0;		// 보낸 요청
		UINT64 m_approved = 0;		// 승인 응답
		UINT64 m_rejected = 0;		// 거절 응답 (사유별 수는 SHuntStats::m_rejections)
		UINT64 m_hits = 0;			// 내가 시전자인 타격 항목
		UINT64 m_damage = 0;		// 그 타격의 피해 합
	};

	// 사냥 행동(m_targets)과 스킬 검증기(나머지)의 집계. 앱 워커별로 하나씩 두고 그 워커에서만 갱신한다.
	// 요청·승인·거절·타격·피해는 스킬별 집계가 원본이고, 전체 값은 결과를 쓸 때 합산한다.
	struct SHuntStats
	{
		UINT64 m_targets = 0;			// 대상을 골라 걸어가기 시작한 수
		UINT64 m_unanswered = 0;		// Ready에서 벗어날 때 응답을 받지 못한 스킬 요청
		UINT64 m_abandoned = 0;			// 강제 종료로 응답을 기다리지 않고 버린 스킬 요청
		UINT64 m_kills = 0;				// 내 타격으로 체력이 0이 된 몬스터
		UINT64 m_unexpectedResponses = 0;	// 대기 중인 요청이 없는데 온 응답
		UINT64 m_responseTimeSumMicroseconds = 0;	// 짝지은 응답(승인·거절)의 송신부터 처리까지 시간
		UINT64 m_responseTimeMaxMicroseconds = 0;
		std::array<UINT64, static_cast<size_t>(GameData::EResultCode::End)> m_rejections{};	// 거절 사유별 수
		std::unordered_map<std::uint32_t, SHuntSkillStats> m_skills;	// 스킬 ID별 집계

		// 앱 워커의 Tick 간격만큼 늦게 잡힐 수 있다.
		void RecordResponseTime(UINT64 elapsedMicroseconds) noexcept
		{
			m_responseTimeSumMicroseconds += elapsedMicroseconds;
			m_responseTimeMaxMicroseconds = (std::max)(m_responseTimeMaxMicroseconds, elapsedMicroseconds);
		}

		void Merge(const SHuntStats &stats) noexcept
		{
			m_targets += stats.m_targets;
			m_unanswered += stats.m_unanswered;
			m_abandoned += stats.m_abandoned;
			m_kills += stats.m_kills;
			m_unexpectedResponses += stats.m_unexpectedResponses;
			m_responseTimeSumMicroseconds += stats.m_responseTimeSumMicroseconds;
			m_responseTimeMaxMicroseconds = (std::max)(m_responseTimeMaxMicroseconds, stats.m_responseTimeMaxMicroseconds);
			for (size_t index = 0; index < m_rejections.size(); ++index)
			{
				m_rejections[index] += stats.m_rejections[index];
			}
			for (const auto &[skillId, skill] : stats.m_skills)
			{
				SHuntSkillStats &total = m_skills[skillId];
				total.m_requested += skill.m_requested;
				total.m_approved += skill.m_approved;
				total.m_rejected += skill.m_rejected;
				total.m_hits += skill.m_hits;
				total.m_damage += skill.m_damage;
			}
		}
	};
}
