#pragma once

namespace ClientNetworkLib
{
	struct SClientNetworkSettings;
}

namespace Game
{
	// DummyClient 구역의 공통 설정. 기능별 설정(Move: 등)은 해당 기능을 붙일 때 별도 구역으로 추가한다.
	struct SDummyClientConfig
	{
		static constexpr DWORD kMaxBotNumber = 99999;
		static constexpr size_t kBotNumberDigits = 5;

		std::string m_ip;
		USHORT m_port = 0;
		DWORD m_clientCount = 1;
		std::wstring m_botPrefix = L"BOT_";
		DWORD m_accountBase = 1;
		DWORD m_appWorkerCount = 1;
		DWORD m_connectIntervalMilliseconds = 100;
		DWORD m_connectAttemptsPerInterval = 50;
		DWORD m_connectTimeoutMilliseconds = 5000;
		DWORD m_loginTimeoutMilliseconds = 5000;
		DWORD m_worldEntryTimeoutMilliseconds = 5000;
		DWORD m_tickIntervalMilliseconds = 1;
		DWORD m_moveTickMilliseconds = 50;
		DWORD m_runDurationMilliseconds = 60000;
		DWORD m_drainTimeoutMilliseconds = 5000;

		// 설정을 한 번 읽고 검증한다. 실패하면 결과 파일에 기록할 사유를 반환한다.
		[[nodiscard]]
		static const char *Load(const std::filesystem::path &path, ClientNetworkLib::SClientNetworkSettings &outNetwork,
			SDummyClientConfig &outConfig);
	};
}
