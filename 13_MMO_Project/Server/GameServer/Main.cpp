#include "pch.h"
#include "SContentsRuntimeSettings.h"
#include "MHLib/utils/SLoggingSettings.h"
#include "SWorldSettings.h"
#include "SProfileSettings.h"
#include "IServerPacketHandler.g.h"
#include "PacketTypes.g.h"
#include "ServerPacketDispatch.g.h"
#include "ServerPacketSend.g.h"
#include "CPlayerSessionRegistry.h"
#include "CMapManager.h"
#include "CGameServer.h"
#include "Server/GameDataAll.g.h"

int main(void)
{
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
	ServerNetworkLib::SServerNetworkSettings network{};
	ContentsRuntimeLib::SContentsRuntimeSettings contents{};
	MHLib::utils::SLoggingSettings logging{};
	GameServer::SWorldSettings world{};
	GameServer::SProfileSettings profile{};
	const wchar_t *pError = nullptr;
	if (!ServerNetworkLib::SServerNetworkSettings::Load(loader, network, pError)
		|| !ContentsRuntimeLib::SContentsRuntimeSettings::Load(loader, contents, pError)
		|| !MHLib::utils::SLoggingSettings::Load(loader, logging, pError)
		|| !GameServer::SWorldSettings::Load(loader, world, pError)
		|| !GameServer::SProfileSettings::Load(loader, profile, pError))
	{
		g_pLogger->WriteLogConsole(ELogLevel::Error, L"event=config_invalid | %ls", pError);
		return 2;
	}

	// 비동기 로거가 시작되기 전이므로 설정 로드 결과는 콘솔에 남긴다.
	if (logging.m_consoleLevel <= ELogLevel::Info)
	{
		g_pLogger->WriteLogConsole(ELogLevel::Info, L"event=config_loaded | Config.conf의 필수 설정을 불러왔습니다.");
	}

	// 로컬 검증 경로는 외부 주소나 다른 패킷 모드로 열지 않는다.
	if (network.m_ip != "127.0.0.1" || network.m_packetMode != NetworkCommonLib::EPacketMode::Lan)
	{
		g_pLogger->WriteLogConsole(ELogLevel::Error, L"event=login_endpoint_rejected | IP는 127.0.0.1, PACKET_MODE는 Lan이어야 합니다.");
		return 2;
	}
	network.m_packetCode = NetworkCommonLib::SPacketHeader{}.m_code;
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
	if (!profiler.Start(L"LogFile/Profile", profile.m_interval))
	{
		g_pLogger->WriteLogConsole(ELogLevel::Error, L"event=profiler_start_failed | 프로파일 출력 폴더를 만들지 못했습니다.");
		g_pLogger->Stop();
		return 1;
	}
	MHLib::utils::g_pProfiler = &profiler;

	// 패킷 수. 생성 dispatch가 결과별로 센다(지표 출력은 6-5).
	Game::SPacketCounters packetCounters;
	Game::g_pPacketCounters = &packetCounters;
	g_pLogger->WriteLog(ELogLevel::Info, L"GameServer", 0, std::source_location::current(),
		L"event=profiler_started interval_sec=%lld | 프로파일러를 시작했습니다.", static_cast<int64>(profile.m_interval.count()));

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

	auto upServer = std::make_unique<GameServer::CGameServer>(contents.m_workerCount, contents.m_frameInterval, world.m_sectorViewRadius);
	if (!upServer->StartContents())
	{
		g_pLogger->WriteLogConsole(ELogLevel::Error, L"event=contents_start_failed | 허브 워커를 시작하지 못했습니다.");
		g_pLogger->Stop();
		return 1;
	}
	g_pLogger->WriteLog(ELogLevel::Info, L"GameServer", 0, std::source_location::current(),
		L"event=contents_started worker_count=%zu frame_interval_ms=%lld | 허브를 등록하고 콘텐츠 런타임을 시작했습니다.",
		contents.m_workerCount, static_cast<int64>(contents.m_frameInterval.count()));
	ServerNetworkLib::g_pServer = upServer.get();
	std::thread networkThread(&GameServer::CGameServer::RunNetwork, std::ref(*upServer), std::cref(network));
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

	// 프로파일 CSV는 로거 스레드가 주기 콜백에서 쓴다.
	g_pLogger->SetPeriodicCallback([&profiler]()
		{
			profiler.Poll();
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
	profiler.Stop();
	// 기존 서버와 같은 종료 경계다. NetworkLib 워커의 정상 종료 개선은 여기서 다루지 않는다.
	g_pLogger->WriteLogConsole(ELogLevel::Info, L"event=game_server_stopped | 게임 서버 프로세스를 종료합니다.");
	fflush(nullptr);
	ExitProcess(0);
}
