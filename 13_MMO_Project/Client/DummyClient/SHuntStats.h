#pragma once

namespace Game
{
	// 사냥 행동의 집계. 앱 워커별로 하나씩 두고 그 워커에서만 갱신한다.
	// 거절은 사유별로 SDummyRunStats::m_skillRejections에 센다.
	struct SHuntStats
	{
		UINT64 m_targets = 0;			// 대상을 골라 걸어가기 시작한 수
		UINT64 m_skillRequested = 0;	// 보낸 스킬 요청
		UINT64 m_skillApproved = 0;		// 승인 응답
		UINT64 m_unanswered = 0;		// Ready에서 벗어날 때 응답을 받지 못한 스킬 요청
		UINT64 m_abandoned = 0;			// 강제 종료로 응답을 기다리지 않고 버린 스킬 요청
		UINT64 m_hits = 0;				// 내가 시전자인 타격 항목 (타수마다 하나)
		UINT64 m_damage = 0;			// 그 타격의 피해 합
		UINT64 m_kills = 0;				// 내 타격으로 체력이 0이 된 몬스터

		void Merge(const SHuntStats &stats) noexcept
		{
			m_targets += stats.m_targets;
			m_skillRequested += stats.m_skillRequested;
			m_skillApproved += stats.m_skillApproved;
			m_unanswered += stats.m_unanswered;
			m_abandoned += stats.m_abandoned;
			m_hits += stats.m_hits;
			m_damage += stats.m_damage;
			m_kills += stats.m_kills;
		}
	};
}
