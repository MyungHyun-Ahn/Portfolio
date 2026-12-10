#pragma once

namespace Game
{
	struct SDummyFailure
	{
		const char *m_pReason;
		DWORD m_botNumber;
		EDummyPhase m_phase;
		DWORD m_error;
		UINT64 m_detail;	// 사유별 추가 값 (예: 시야 오류의 객체 ID)
	};

	// 앱 워커별로 하나씩 두고 그 워커에서만 갱신한다. 합산은 워커가 모두 합류한 뒤에 한다.
	// 기능별 집계는 하위 구조로 둔다.
	struct SDummyRunStats
	{
		std::array<UINT64, kDummyPhaseNames.size()> m_stages{};
		std::array<UINT64, static_cast<size_t>(GameData::EResultCode::End)> m_skillRejections{};
		SMoveStats m_move;
		SHuntStats m_hunt;
		SViewStats m_view;
		UINT64 m_firstReady = 0;			// 처음 Ready가 된 봇 수 (재입장 제외)
		UINT64 m_gracefulDisconnects = 0;	// 재접속을 위해 정상 종료로 끊은 수
		UINT64 m_abruptDisconnects = 0;		// 재접속을 위해 강제 종료로 끊은 수
		UINT64 m_reconnectStarted = 0;
		UINT64 m_reconnectReady = 0;
		UINT64 m_reconnectFailures = 0;		// 재접속을 시작한 뒤 다시 Ready가 되기 전에 난 실패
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
			for (size_t i = 0; i < m_skillRejections.size(); ++i) m_skillRejections[i] += stats.m_skillRejections[i];
			m_move.Merge(stats.m_move);
			m_hunt.Merge(stats.m_hunt);
			m_view.Merge(stats.m_view);
			m_firstReady += stats.m_firstReady;
			m_gracefulDisconnects += stats.m_gracefulDisconnects;
			m_abruptDisconnects += stats.m_abruptDisconnects;
			m_reconnectStarted += stats.m_reconnectStarted;
			m_reconnectReady += stats.m_reconnectReady;
			m_reconnectFailures += stats.m_reconnectFailures;
		}

		void Fail(const char *pReason, DWORD botNumber = 0, EDummyPhase phase = EDummyPhase::Idle, DWORD error = 0,
			UINT64 detail = 0) noexcept
		{
			if (m_failureCount < m_failures.size())
			{
				m_failures[static_cast<size_t>(m_failureCount)] = {pReason, botNumber, phase, error, detail};
			}
			++m_failureCount;
		}
	};
}
