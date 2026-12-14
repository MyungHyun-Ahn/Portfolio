#pragma once

namespace DummyClient::Move
{
	// Move 구역 설정. 클릭 이동으로 무작위 목적지를 찍고, 이동 중에는 일정 간격마다 확률적으로 멈추거나 방향을 바꾼다.
	struct SMoveBehaviorConfig
	{
		static constexpr DWORD kProbabilityScale = 10000;
		static constexpr DWORD kDefaultSelfSpeedPercent = 100;

		bool m_isEnabled = true;
		DWORD m_minDistanceCm = 300;
		DWORD m_maxDistanceCm = 1500;
		DWORD m_decisionIntervalMilliseconds = 500;
		DWORD m_redirectProbabilityBps = 2000;
		// 판정마다 그 자리에서 멈출 확률. 정지와 방향 전환 확률의 합은 kProbabilityScale 이하다.
		DWORD m_stopProbabilityBps = 1000;
		DWORD m_idleMinMilliseconds = 500;
		DWORD m_idleMaxMilliseconds = 2000;
		// 자기 이동 속도 비율(%). 100이 아니면 서버보다 빠르거나 느리게 걸어 보정(Sync)을 일부러 일으킨다. 주변 객체 이동 속도도 같이 바뀐다.
		DWORD m_selfSpeedPercent = kDefaultSelfSpeedPercent;
		// 0보다 크면 목적지를 입장 위치 중심 반경 안에서만 고른다. 봇을 한곳에 모아 두는 밀집 시험용.
		DWORD m_areaRadiusCm = 0;
	};
}
