#pragma once

namespace DummyClient::View
{
	// View 구역 설정. 켜면 봇마다 시야 검증기(CViewValidator)를 붙인다.
	struct SViewConfig
	{
		bool m_isEnabled = true;
		// 관찰자 화면 오차: 보이는 봇의 이동 통지를 받을 때 시뮬레이션 좌표와 통지 좌표의 거리를 잰다.
		bool m_isObserverDriftChecked = true;
		DWORD m_observerDriftLimitCm = 300;		// 넘으면 실패. 기준선 분포를 본 뒤 정한다.
	};
}
