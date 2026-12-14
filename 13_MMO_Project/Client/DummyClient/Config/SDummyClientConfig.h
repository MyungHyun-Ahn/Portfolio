#pragma once

namespace ClientNetworkLib
{
	struct SClientNetworkSettings;
}

namespace DummyClient::Config
{
	// DummyClient 구역의 공통 설정과 기능별 구역(Move: 등) 설정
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
		// 0이 아니면 첫 입장(마을)을 마친 뒤 이 맵으로 한 번 옮긴다. 재접속할 때마다 다시 마을을 거쳐 옮긴다. 사냥(Hunt)은 0이 아니어야 한다.
		DWORD m_fieldMapId = 0;
		DWORD m_drainTimeoutMilliseconds = 5000;
		Move::SMoveBehaviorConfig m_move;
		Hunt::SHuntBehaviorConfig m_hunt;
		View::SViewConfig m_view;
		SReconnectConfig m_reconnect;

		// 설정을 한 번 읽고 검증한다. 실패하면 결과 파일에 기록할 사유를 반환한다.
		[[nodiscard]]
		static const char *Load(const std::filesystem::path &path, ClientNetworkLib::SClientNetworkSettings &outNetwork,
			SDummyClientConfig &outConfig);
	};
}
