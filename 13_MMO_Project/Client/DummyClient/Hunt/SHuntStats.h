#pragma once

namespace DummyClient::Hunt
{
	// 사냥 행동의 집계. 앱 워커별로 하나씩 두고 그 워커에서만 갱신한다. 스킬 요청·응답·타격은 Skill::SSkillStats가 센다.
	struct SHuntStats
	{
		UINT64 m_targets = 0;			// 대상을 골라 걸어가기 시작한 수
		UINT64 m_follows = 0;			// 대상이 움직여 목적지를 다시 잡은 수

		void Merge(const SHuntStats &stats) noexcept
		{
			m_targets += stats.m_targets;
			m_follows += stats.m_follows;
		}
	};
}
