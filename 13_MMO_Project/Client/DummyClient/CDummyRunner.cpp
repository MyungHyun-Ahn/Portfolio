#include "pch.h"
#include <algorithm>
#include <fstream>
#include "CClientManager.h"
#include "CClient.h"
#include "SClientNetworkSettings.h"
#include "GameClient.g.h"
#include "Client/GameDataAll.g.h"
#include "IDummyBehavior.h"
#include "SDummyClientConfig.h"
#include "SDummyRunStats.h"
#include "CDummyClient.h"
#include "CDummyRunner.h"

namespace Game
{
	namespace
	{
		using MHLib::utils::ELogLevel;
		using MHLib::utils::g_pLogger;

		bool GetExecutableDirectory(std::filesystem::path &outDirectory)
		{
			std::wstring path(MAX_PATH, L'\0');
			for (;;)
			{
				const DWORD length = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
				if (length == 0)
				{
					return false;
				}
				if (length < path.size())
				{
					path.resize(length);
					break;
				}
				path.resize(path.size() * 2);
			}
			outDirectory = std::filesystem::path(path).parent_path();
			return true;
		}
	}

	void CDummyRunner::addBehaviors(CDummyClient &) const
	{
	}

	void CDummyRunner::runClients(const ClientNetworkLib::SClientNetworkSettings &networkSettings, TClock::time_point deadline)
	{
		struct SAppWork
		{
			SDummyRunStats m_stats;
			std::vector<std::unique_ptr<CDummyClient>> m_clients;
		};

		// 봇이 network를 참조하므로 network를 먼저 선언해 나중에 해제한다.
		ClientNetworkLib::CClientManager network;
		const size_t appWorkerCount = (std::min)(m_config.m_clientCount, m_config.m_appWorkerCount);
		std::vector<SAppWork> work;
		std::vector<std::thread> workers;
		try
		{
			work.resize(appWorkerCount);
			workers.reserve(appWorkerCount);
			m_appWorkers.resize(appWorkerCount);
			for (size_t index = 0; index < m_config.m_clientCount; ++index)
			{
				auto &batch = work[index % appWorkerCount];
				const DWORD botNumber = m_config.m_accountBase + static_cast<DWORD>(index);
				batch.m_clients.push_back(std::make_unique<CDummyClient>(network, m_config, batch.m_stats, botNumber));
				addBehaviors(*batch.m_clients.back());
			}
		}
		catch (const std::exception &)
		{
			m_appWorkers.clear();
			m_stats.Fail("client_storage_failed");
			return;
		}
		if (!network.Init(networkSettings))
		{
			m_appWorkers.clear();
			m_stats.Fail("network_init_failed");
			return;
		}

		enum class ELaunch
		{
			Preparing,
			Start,
			Abort
		};
		std::atomic<ELaunch> launch{ELaunch::Preparing};
		std::atomic<bool> hasFailed{false};
		std::mutex connectScheduleLock;
		TClock::time_point nextConnectInterval{};
		DWORD remainingConnectAttempts = 0;
		const TMilliseconds connectInterval(m_config.m_connectIntervalMilliseconds);
		const TMilliseconds drainTimeout(m_config.m_drainTimeoutMilliseconds);
		const auto pause = [this]
			{
				std::this_thread::sleep_for(TMilliseconds(m_config.m_tickIntervalMilliseconds));
			};

		// 모든 앱 워커가 주기마다 같은 접속 시도 한도를 나눠 쓴다.
		const auto tryStartConnection = [&](CDummyClient &client)
			{
				std::lock_guard scheduleLock(connectScheduleLock);
				const auto now = TClock::now();
				if (hasFailed || now >= deadline)
				{
					return false;
				}
				if (now >= nextConnectInterval)
				{
					nextConnectInterval = now + connectInterval;
					remainingConnectAttempts = m_config.m_connectAttemptsPerInterval;
				}
				if (remainingConnectAttempts == 0)
				{
					return false;
				}
				--remainingConnectAttempts;
				if (client.Start())
				{
					return true;
				}
				hasFailed = true;
				return false;
			};

		const auto runWorker = [&](size_t workerIndex) noexcept
			{
				launch.wait(ELaunch::Preparing);
				if (launch.load() == ELaunch::Abort)
				{
					return;
				}
				auto &[stats, clients] = work[workerIndex];
				auto &result = m_appWorkers[workerIndex];
				result.m_threadId = GetCurrentThreadId();
				result.m_clientCount = clients.size();

				const auto pump = [&]
					{
						for (auto &upClient : clients)
						{
							upClient->Pump();
						}
						if (stats.m_failureCount != 0)
						{
							hasFailed = true;
						}
					};
				const auto hasEnteringClients = [&]
					{
						return std::any_of(clients.begin(), clients.end(), [](const auto &upClient)
							{
								return upClient->IsEntering();
							});
					};
				const auto hasActiveClients = [&]
					{
						return std::any_of(clients.begin(), clients.end(), [](const auto &upClient)
							{
								return upClient->IsActive();
							});
					};

				size_t nextConnect = 0;
				while (!hasFailed && TClock::now() < deadline)
				{
					pump();
					while (nextConnect < clients.size() && tryStartConnection(*clients[nextConnect]))
					{
						++nextConnect;
					}
					if (!hasFailed)
					{
						pause();
					}
				}

				// 새 접속은 멈추고, 이미 접속을 시작한 봇은 Ready나 실패까지 처리한다.
				const auto enterDeadline = TClock::now() + drainTimeout;
				while (!hasFailed && hasEnteringClients() && TClock::now() < enterDeadline)
				{
					pump();
					pause();
				}
				if (!hasFailed && hasEnteringClients())
				{
					stats.Fail("entry_drain_timeout");
					hasFailed = true;
				}

				for (auto &upClient : clients)
				{
					upClient->Close();
				}
				const auto terminalDeadline = TClock::now() + drainTimeout;
				while (hasActiveClients() && TClock::now() < terminalDeadline)
				{
					pump();
					pause();
				}
				if (hasActiveClients())
				{
					stats.Fail("terminal_timeout");
				}
				result.m_readyCount = stats.m_stages[static_cast<size_t>(EDummyPhase::Ready)];
				result.m_terminalCount = stats.m_stages[static_cast<size_t>(EDummyPhase::Terminal)];
			};

		try
		{
			for (size_t workerIndex = 0; workerIndex < work.size(); ++workerIndex)
			{
				workers.emplace_back(runWorker, workerIndex);
			}
			launch.store(ELaunch::Start);
		}
		catch (const std::exception &)
		{
			m_stats.Fail("app_worker_start_failed");
			m_appWorkers.clear();
			launch.store(ELaunch::Abort);
		}
		launch.notify_all();
		for (auto &worker : workers)
		{
			worker.join();
		}
		for (const auto &batch : work)
		{
			m_stats.Merge(batch.m_stats);
		}
		network.Stop();
	}

	bool CDummyRunner::saveSummary(const std::filesystem::path &path, const std::string &runId,
		const ClientNetworkLib::SClientNetworkSettings &networkSettings, long long startUnixMilliseconds, int exitCode) const
	{
		const auto endUnixMilliseconds = std::chrono::duration_cast<TMilliseconds>(
			std::chrono::system_clock::now().time_since_epoch()).count();
				std::ofstream file(path, std::ios::binary);
		file << "{\n  \"run_id\": \"" << runId << "\", \"exit_code\": " << exitCode
			<< ", \"start_unix_ms\": " << startUnixMilliseconds << ", \"end_unix_ms\": " << endUnixMilliseconds
			<< ",\n  \"settings\": {\"ip\": \"" << m_config.m_ip << "\", \"port\": " << m_config.m_port
			<< ", \"client_count\": " << m_config.m_clientCount << ", \"bot_prefix\": \"" << ToAsciiString(m_config.m_botPrefix) << "\""
			<< ", \"account_base\": " << m_config.m_accountBase
			<< ", \"packet_mode\": \"" << (networkSettings.m_packetMode == NetworkCommonLib::EPacketMode::Lan ? "Lan" : "Net") << "\""
			<< ", \"workers\": " << networkSettings.m_workerCount << ", \"recv_buffer_bytes\": " << networkSettings.m_recvBufferBytes
			<< ", \"app_worker_count\": " << m_config.m_appWorkerCount
			<< ", \"connect_interval_ms\": " << m_config.m_connectIntervalMilliseconds
			<< ", \"connect_attempts_per_interval\": " << m_config.m_connectAttemptsPerInterval
			<< ", \"connect_timeout_ms\": " << m_config.m_connectTimeoutMilliseconds
			<< ", \"login_timeout_ms\": " << m_config.m_loginTimeoutMilliseconds
			<< ", \"world_entry_timeout_ms\": " << m_config.m_worldEntryTimeoutMilliseconds
			<< ", \"drain_timeout_ms\": " << m_config.m_drainTimeoutMilliseconds
			<< ", \"tick_interval_ms\": " << m_config.m_tickIntervalMilliseconds
			<< ", \"move_tick_ms\": " << m_config.m_moveTickMilliseconds
			<< ", \"run_duration_ms\": " << m_config.m_runDurationMilliseconds << "},\n  \"stages\": {";
		const size_t phaseCount = kDummyPhaseNames.size();
		for (size_t index = 1; index < phaseCount; ++index)
		{
			file << (index == 1 ? "" : ", ") << '"' << kDummyPhaseNames[index] << "\": " << m_stats.m_stages[index];
		}
		file << "},\n  \"failure_count\": " << m_stats.m_failureCount << ",\n  \"failures\": [";
		for (size_t index = 0; index < m_stats.m_failureCount && index < m_stats.m_failures.size(); ++index)
		{
			const auto &failure = m_stats.m_failures[index];
			const std::wstring loginId = failure.m_botNumber == 0 ? L"" : CDummyClient::MakeLoginId(m_config.m_botPrefix,
				failure.m_botNumber);
			file << (index == 0 ? "" : ", ") << "{\"reason\": \"" << failure.m_pReason
				<< "\", \"bot\": \"" << ToAsciiString(loginId)
				<< "\", \"phase\": \"" << kDummyPhaseNames[static_cast<size_t>(failure.m_phase)] << "\", \"error\": " << failure.m_error
				<< '}';
		}
		file << "],\n  \"app_workers\": [";
		for (size_t index = 0; index < m_appWorkers.size(); ++index)
		{
			const auto &worker = m_appWorkers[index];
			file << (index == 0 ? "" : ", ") << "{\"thread_id\": " << worker.m_threadId << ", \"clients\": " << worker.m_clientCount
				<< ", \"ready\": " << worker.m_readyCount << ", \"terminals\": " << worker.m_terminalCount << '}';
		}
		file << "]\n}\n";
		file.close();
		return static_cast<bool>(file);
	}

	int CDummyRunner::Run(TClock::time_point processStart)
	{
		const auto start = std::chrono::duration_cast<TMilliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
		const std::string runId = std::to_string(start) + "-" + std::to_string(GetCurrentProcessId());
		std::filesystem::path directory;
		if (!GetExecutableDirectory(directory))
		{
			g_pLogger->WriteLogConsole(ELogLevel::Error, L"event=module_path_failed | 실행 파일 경로를 확인하지 못했습니다.");
			return 1;
		}
		const auto runDirectory = directory / L"DummyReports" / runId;
		std::error_code error;
		if (!std::filesystem::create_directories(runDirectory, error))
		{
			g_pLogger->WriteLogConsole(ELogLevel::Error, L"event=report_directory_failed | 결과 디렉터리를 만들지 못했습니다: %ls",
				runDirectory.c_str());
			return 1;
		}
		const auto report = runDirectory / L"RunSummary.json";
		g_pLogger->WriteLogConsole(ELogLevel::Info, L"event=dummy_start | 결과 파일: %ls", report.c_str());

		int exitCode = 0;
		ClientNetworkLib::SClientNetworkSettings networkSettings;
		std::unique_ptr<GameData::Client::CGameDataTables> upGameData;
		if (const char *pError = SDummyClientConfig::Load(directory / L"DummyClientConfig.conf", networkSettings, m_config))
		{
			m_stats.Fail(pError);
			exitCode = 2;
		}
		else
		{
			// 테이블 묶음은 프로세스에 하나만 둘 수 있으므로 워커가 모두 합류할 때까지 여기서 들고 있는다.
			try
			{
				upGameData = GameData::Client::CGameDataTables::Load(directory / L"Data" / L"Client");
			}
			catch (const std::exception &)
			{
				upGameData.reset();
			}
			if (!upGameData)
			{
				m_stats.Fail("game_data_load_failed");
				exitCode = 2;
			}
		}
		if (exitCode == 0)
		{
			runClients(networkSettings, processStart + TMilliseconds(m_config.m_runDurationMilliseconds));
			// 완료 기준은 전원 Ready다. 실행 기한 안에 접속하지 못한 봇도 미도달로 실패 처리한다.
			if (m_stats.m_stages[static_cast<size_t>(EDummyPhase::Ready)] < m_config.m_clientCount)
			{
				m_stats.Fail("ready_count_short");
			}
			exitCode = m_stats.m_failureCount == 0 ? 0 : 1;
		}
		if (!saveSummary(report, runId, networkSettings, start, exitCode))
		{
			g_pLogger->WriteLogConsole(ELogLevel::Error, L"event=report_write_failed | 결과 파일을 저장하지 못했습니다: %ls",
				report.c_str());
			return 1;
		}
		g_pLogger->WriteLogConsole(exitCode == 0 ? ELogLevel::Info : ELogLevel::Error,
			L"event=dummy_finished exit_code=%d ready=%llu clients=%lu failures=%llu | 더미 실행을 종료했습니다.", exitCode,
			m_stats.m_stages[static_cast<size_t>(EDummyPhase::Ready)], m_config.m_clientCount, m_stats.m_failureCount);
		return exitCode;
	}
}
