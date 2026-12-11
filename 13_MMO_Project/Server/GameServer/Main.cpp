#include "pch.h"
#include <pdh.h>
#include "SContentsRuntimeSettings.h"
#include "MHLib/utils/SLoggingSettings.h"
#include "SWorldSettings.h"
#include "SProfileSettings.h"
#include "SMetricsSettings.h"
#include "SGameServerConfig.h"
#include "IServerPacketHandler.g.h"
#include "PacketTypes.g.h"
#include "ServerPacketDispatch.g.h"
#include "ServerPacketSend.g.h"
#include "CPlayerSessionRegistry.h"
#include "CMapManager.h"
#include "CGameServer.h"
#include "Server/GameDataAll.g.h"
#include "MetricsSnapshot.h"
#include "CMetricsExporter.h"
#include "CSystemMetrics.h"
#include "ServerMetrics.h"
#include "GameServerMetrics.h"
#include "Packet/Game/Custom/GameProtocol.h"

int main(void)
{
	MHLib::diagnostics::CCrashDump::Init();
	using MHLib::utils::ELogLevel;
	using MHLib::utils::g_pLogger;
	SetConsoleOutputCP(CP_UTF8);
	g_pLogger = MHLib::utils::CLogger::GetInstance();
	MHLib::utils::CFileLoader loader;
	if (!loader.Parse(L"Config.conf"))
	{
		g_pLogger->WriteLogConsole(ELogLevel::Error, L"event=config_read_failed | Config.conf를 읽지 못했습니다.");
		return 2;
	}
	GameServer::SGameServerConfig config{};
	const wchar_t *pError = nullptr;
	if (!GameServer::SGameServerConfig::Load(loader, config, pError))
	{
		g_pLogger->WriteLogConsole(ELogLevel::Error, L"event=config_invalid | %ls", pError);
		return 2;
	}

	// 비동기 로거가 시작되기 전이므로 설정 로드 결과는 콘솔에 남긴다.
	if (config.m_logging.m_consoleLevel <= ELogLevel::Info)
	{
		g_pLogger->WriteLogConsole(ELogLevel::Info, L"event=config_loaded | Config.conf의 필수 설정을 불러왔습니다.");
	}

	// 모든 인터페이스(0.0.0.0)로는 열지 않는다. 외부 접속은 받을 주소(예: 서버 노드의 Tailscale IPv4)를 지정한다.
	// 클라이언트 접속은 Net 모드만 받는다. Lan 모드는 서버 간 통신용으로 남겨 둔다.
	if (config.m_network.m_ip == "0.0.0.0" || config.m_network.m_packetMode != NetworkCommonLib::EPacketMode::Net)
	{
		g_pLogger->WriteLogConsole(ELogLevel::Error,
			L"event=login_endpoint_rejected | IP는 0.0.0.0이 아닌 구체적인 IPv4, PACKET_MODE는 Net이어야 합니다.");
		return 2;
	}
	config.m_network.m_packetCode = NetworkCommonLib::SPacketHeader{}.m_code;
	MHLib::security::CEncryption::sm_packetKey = Game::kPacketKey;
	const auto &logging = config.m_logging;
	if (!g_pLogger->Start(L"LogFile", logging.m_consoleLevel, logging.m_fileLevel, logging.m_pollInterval, logging.m_queueCapacity))
	{
		g_pLogger->WriteLogConsole(ELogLevel::Error, L"event=logger_start_failed | 게임 서버 로거를 시작하지 못했습니다.");
		return 2;
	}
	g_pLogger->RegisterLogProducer();
	g_pLogger->WriteLog(ELogLevel::Info, L"GameServer", 0, std::source_location::current(),
		L"event=logger_started | 비동기 로거를 시작했습니다.");
	// 코드 구간 프로파일. 측정 자리(CProfilePoint)의 스레드별 누적값을 주기마다 CSV로 쓴다.
	MHLib::utils::CProfiler profiler;
	if (!profiler.Start(L"LogFile/Profile", config.m_profile.m_interval))
	{
		g_pLogger->WriteLogConsole(ELogLevel::Error, L"event=profiler_start_failed | 프로파일 출력 폴더를 만들지 못했습니다.");
		g_pLogger->Stop();
		return 1;
	}
	MHLib::utils::g_pProfiler = &profiler;

	// 패킷 수. 생성 dispatch가 결과별로 센다. 지표 수집(CGameServerMetrics)이 읽는다.
	Game::SPacketCounters packetCounters;
	Game::g_pPacketCounters = &packetCounters;
	g_pLogger->WriteLog(ELogLevel::Info, L"GameServer", 0, std::source_location::current(),
		L"event=profiler_started interval_sec=%lld | 프로파일러를 시작했습니다.", static_cast<int64>(config.m_profile.m_interval.count()));

	constexpr uint32 kExecutablePathCapacity = 32768;
	std::wstring executablePath(kExecutablePathCapacity, wchar_t{});
	const auto pathLength = GetModuleFileNameW(nullptr, executablePath.data(), kExecutablePathCapacity);
	if (pathLength == 0 || pathLength >= kExecutablePathCapacity)
	{
		g_pLogger->WriteLogConsole(ELogLevel::Error, L"event=game_data_start_failed | 게임 서버 실행 경로를 확인하지 못했습니다.");
		g_pLogger->Stop();
		return 1;
	}
	executablePath.resize(pathLength);
	const auto executableDirectory = std::filesystem::path(executablePath).parent_path();
	const auto upTables = GameData::Server::CGameDataTables::Load(executableDirectory / "Data" / "Server");
	if (!upTables)
	{
		g_pLogger->WriteLogConsole(ELogLevel::Error, L"event=game_data_start_failed | 필수 서버 게임 데이터를 불러오지 못했습니다.");
		g_pLogger->Stop();
		return 1;
	}
	// 지속 범위는 맵 프레임마다 틱을 하나만 처리한다. 틱 간격이 프레임 간격의 2배 이상이어야 늦어진 프레임의 틱을 다음 프레임에 따라잡는다.
	const int64 minTickIntervalMs = static_cast<int64>(GameData::Server::Skill::CSkillTable::GetMinTickIntervalMs());
	const int64 frameIntervalMs = static_cast<int64>(config.m_contents.m_frameInterval.count());
	if (minTickIntervalMs != 0 && minTickIntervalMs < 2 * frameIntervalMs)
	{
		g_pLogger->WriteLogConsole(ELogLevel::Error,
			L"event=skill_tick_interval_too_short min_tick_interval_ms=%lld frame_interval_ms=%lld | 지속 스킬의 피해 간격이 맵 프레임 간격의 2배보다 짧습니다.",
			minTickIntervalMs, frameIntervalMs);
		g_pLogger->Stop();
		return 1;
	}
	auto upServer = std::make_unique<GameServer::CGameServer>(config);
	if (!upServer->StartContents())
	{
		g_pLogger->WriteLogConsole(ELogLevel::Error, L"event=contents_start_failed | 허브 워커를 시작하지 못했습니다.");
		g_pLogger->Stop();
		return 1;
	}
	g_pLogger->WriteLog(ELogLevel::Info, L"GameServer", 0, std::source_location::current(),
		L"event=contents_started worker_count=%zu frame_interval_ms=%lld | 허브를 등록하고 콘텐츠 런타임을 시작했습니다.",
		config.m_contents.m_workerCount, static_cast<int64>(config.m_contents.m_frameInterval.count()));
	ServerNetworkLib::g_pServer = upServer.get();
	std::thread networkThread(&GameServer::CGameServer::RunNetwork, std::ref(*upServer), std::cref(config.m_network));
	if (!upServer->WaitUntilReady())
	{
		networkThread.join();
		upServer->StopContents();
		g_pLogger->WriteLogConsole(ELogLevel::Error, L"event=game_server_start_failed | 게임 서버를 시작하지 못했습니다.");
		if (upServer->HasStartedBackgroundWork())
		{
			ExitProcess(1);
		}
		ServerNetworkLib::g_pServer = nullptr;
		g_pLogger->Stop();
		return 1;
	}

	// Prometheus 지표. METRICS_PORT가 0이면 끈다. 리스너를 열지 못해도 서버는 계속 시작한다.
	MetricsLib::CMetricsExporter metricsExporter;
	std::optional<MetricsLib::CSystemMetrics> systemMetrics;
	ServerMetrics::CServerMetrics serverMetrics;
	GameServer::CGameServerMetrics gameServerMetrics;
	std::function<void()> publishMetrics;
	if (config.m_metrics.m_port != 0)
	{
		uint16 boundPort = 0;
		if (metricsExporter.Start(config.m_metrics.m_bindAddress, config.m_metrics.m_port, boundPort))
		{
			systemMetrics.emplace();
			g_pLogger->WriteLog(ELogLevel::Info, L"GameServer", 0, std::source_location::current(),
				L"event=metrics_started port=%u | 메트릭 리스너를 시작했습니다.", static_cast<unsigned>(boundPort));
			publishMetrics = metricsExporter.CreatePublishCallback(
				[&server = *upServer, &systemMetrics, &serverMetrics, &gameServerMetrics,
					lastSample = std::chrono::steady_clock::time_point{}](MetricsLib::SMetricsSnapshot &outMetrics) mutable
				{
					const auto now = std::chrono::steady_clock::now();
					const bool hasPreviousSample = lastSample != std::chrono::steady_clock::time_point{};
					if (hasPreviousSample && now - lastSample < std::chrono::seconds{1})
					{
						return false;
					}
					// 목표 주기 대신 같은 수집 콜백의 실제 표본 간격을 사용한다.
					const double elapsedSeconds = hasPreviousSample ? std::chrono::duration<double>(now - lastSample).count() : 0.0;
					lastSample = now;
					gameServerMetrics.Collect(server.GetMapManager(), outMetrics);
					serverMetrics.Collect(server, elapsedSeconds, outMetrics);
					systemMetrics->Collect(outMetrics);
					return true;
				});
		}
		else
		{
			g_pLogger->WriteLog(ELogLevel::Error, L"GameServer", 0, std::source_location::current(),
				L"event=metrics_start_failed port=%u | 메트릭 리스너를 시작하지 못했습니다. 게임 서버는 계속 시작합니다.",
				static_cast<unsigned>(config.m_metrics.m_port));
		}
	}

	// 로거의 주기 콜백 자리는 하나다. 프로파일 CSV와 지표 게시를 같은 콜백에서 차례로 한다.
	g_pLogger->SetPeriodicCallback([&profiler, &publishMetrics]()
		{
			profiler.Poll();
			if (publishMetrics)
			{
				publishMetrics();
			}
		});
	std::string command;
	while (std::getline(std::cin, command))
	{
		if (command == "/exit")
		{
			break;
		}
	}
	upServer->StopContents();
	// 콜백 해제는 진행 중인 Poll까지 기다리므로 그 뒤에 마지막 값을 쓴다.
	g_pLogger->SetPeriodicCallback({});
	metricsExporter.Stop();
	systemMetrics.reset();
	profiler.Stop();
	// 기존 서버와 같은 종료 경계다. NetworkLib 워커의 정상 종료 개선은 여기서 다루지 않는다.
	g_pLogger->WriteLogConsole(ELogLevel::Info, L"event=game_server_stopped | 게임 서버 프로세스를 종료합니다.");
	fflush(nullptr);
	ExitProcess(0);
}
