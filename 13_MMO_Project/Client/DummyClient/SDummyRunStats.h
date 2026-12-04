#pragma once

namespace Game
{
	struct SDummyFailure
	{
		const char *m_pReason;
		DWORD m_botNumber;
		EDummyPhase m_phase;
		DWORD m_error;
	};

	// 앱 워커별로 하나씩 두고 그 워커에서만 갱신한다. 합산은 워커가 모두 합류한 뒤에 한다.
	// 기능별 집계는 하위 구조로 둔다.
	struct SDummyRunStats
	{
		std::array<UINT64, kDummyPhaseNames.size()> m_stages{};
		SMoveStats m_move;
		UINT64 m_failureCount = 0;
		std::array<SDummyFailure, 16> m_failures{};

		// 샘플을 자르더라도 전체 실패 건수는 유지한다.
		void Merge(const SDummyRunStats &stats) noexcept
		{
			const size_t stageCount = m_stages.size();
			for (size_t index = 0; index < stageCount; ++index)
			{
				m_stages[index] += stats.m_stages[index];
			}
			for (size_t index = 0; m_failureCount + index < m_failures.size() && index < stats.m_failureCount; ++index)
			{
				m_failures[static_cast<size_t>(m_failureCount) + index] = stats.m_failures[index];
			}
			m_failureCount += stats.m_failureCount;
			m_move.Merge(stats.m_move);
		}

		void Fail(const char *pReason, DWORD botNumber = 0, EDummyPhase phase = EDummyPhase::Idle, DWORD error = 0) noexcept
		{
			if (m_failureCount < m_failures.size())
			{
				m_failures[static_cast<size_t>(m_failureCount)] = {pReason, botNumber, phase, error};
			}
			++m_failureCount;
		}
	};
}
