#pragma once

namespace DummyClient::Config
{
	enum class EDisconnectMode
	{
		Graceful,	// 새 이동 요청을 멈추고 미응답이 0이 되면 닫는다.
		Abrupt,		// 이동 중이어도 바로 닫는다. 남은 미응답은 버린 요청으로 센다.
		Mixed		// 끊을 때마다 정상·강제를 번갈아 고른다.
	};

	inline constexpr std::array kDisconnectModeNames{"Graceful", "Abrupt", "Mixed"};

	// Reconnect 구역 설정. 주기마다 정한 수의 봇을 끊고, 종료 이벤트를 처리한 뒤 같은 로그인 ID로 다시 접속한다.
	struct SReconnectConfig
	{
		DWORD m_disconnectIntervalMilliseconds = 1000;
		DWORD m_disconnectCountPerInterval = 0;		// 0이면 재접속하지 않는다.
		EDisconnectMode m_disconnectMode = EDisconnectMode::Graceful;
	};
}
