#include "pch.h"
#include <algorithm>
#include <fstream>
#include "CClientManager.h"
#include "CClient.h"
#include "SClientNetworkSettings.h"
#include "GameClient.g.h"
#include "Client/GameDataAll.g.h"
#include "Interface/IDummyBehavior.h"
#include "Interface/SDummyEvent.h"
#include "Interface/IDummyValidator.h"
#include "Move/SMoveBehaviorConfig.h"
#include "Hunt/SHuntBehaviorConfig.h"
#include "Config/SReconnectConfig.h"
#include "View/SViewConfig.h"
#include "Config/SDummyClientConfig.h"
#include "Move/SMoveStats.h"
#include "Hunt/SHuntStats.h"
#include "Skill/SSkillStats.h"
#include "View/SViewStats.h"
#include "SDummyRunStats.h"
#include "CDummyClient.h"
#include "Move/CMoveBehavior.h"
#include "Hunt/CHuntBehavior.h"
#include "Move/CMoveValidator.h"
#include "Skill/CSkillValidator.h"
#include "View/CViewValidator.h"
#include "CDummyRunner.h"

namespace DummyClient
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
		// 결과 파일의 구간 통계 주기
		constexpr std::chrono::seconds kIntervalPeriod{60};

		Skill::SPerSkillStats SumSkills(const Skill::SSkillStats &stats) noexcept
		{
			Skill::SPerSkillStats total;
			for (const auto &[skillId, skill] : stats.m_skills)
			{
				total.m_requested += skill.m_requested;
				total.m_approved += skill.m_approved;
				total.m_rejected += skill.m_rejected;
				total.m_hits += skill.m_hits;
				total.m_damage += skill.m_damage;
			}
			return total;
		}

		// 두 누적 히스토그램의 차이에서 백분위가 든 구간의 상한(ms)을 쓴다. 표본이 없으면 null이다.
		// 상한을 넘은 칸이면 overflowMicroseconds(관측 최댓값)를 쓰고, 0이면(구간 최댓값을 모름) 문자열 "over"를 쓴다.
		template <size_t BoundCount>
		void WriteIntervalPercentile(std::ostream &file, const std::array<UINT64, BoundCount> &boundsMicroseconds,
			const std::array<UINT64, BoundCount + 1> &current, const std::array<UINT64, BoundCount + 1> &previous, UINT64 percentile,
			UINT64 overflowMicroseconds)
		{
			UINT64 total = 0;
			for (size_t index = 0; index <= BoundCount; ++index)
			{
				total += current[index] - previous[index];
			}
			if (total == 0)
			{
				file << "null";
				return;
			}
			const UINT64 rank = (total * percentile + 99) / 100;
			UINT64 count = 0;
			size_t index = 0;
			for (; index < BoundCount; ++index)
			{
				count += current[index] - previous[index];
				if (count >= rank)
				{
					break;
				}
			}
			constexpr double kMicrosecondsPerMillisecond = 1000.0;
			if (index < BoundCount)
			{
				file << boundsMicroseconds[index] / kMicrosecondsPerMillisecond;
			}
			else if (overflowMicroseconds != 0)
			{
				file << overflowMicroseconds / kMicrosecondsPerMillisecond;
			}
			else
			{
				file << "\"over\"";
			}
		}
	}

	void CDummyRunner::attachFeatures(CDummyClient &client, SDummyRunStats &stats) const
	{
		if (m_config.m_move.m_isEnabled)
		{
			client.AddBehavior(std::make_unique<Move::CMoveBehavior>(m_config.m_move, stats.m_move));
		}
		// 사냥도 대상에게 걸어가므로 이동 응답 검증을 같이 붙인다. 설정에서 둘은 함께 켤 수 없다.
		if (m_config.m_hunt.m_isEnabled)
		{
			client.AddBehavior(std::make_unique<Hunt::CHuntBehavior>(m_config.m_hunt, stats.m_hunt));
		}
		if (m_config.m_move.m_isEnabled || m_config.m_hunt.m_isEnabled)
		{
			client.AddValidator(std::make_unique<Move::CMoveValidator>(stats.m_move));
		}
		// 스킬을 쓰지 않는 봇도 요청하지 않은 스킬 응답은 실패로 잡도록 항상 붙인다.
		client.AddValidator(std::make_unique<Skill::CSkillValidator>(stats.m_skill));
		if (m_config.m_view.m_isEnabled)
		{
			client.AddValidator(std::make_unique<View::CViewValidator>(m_config, stats.m_view));
		}
	}

	void CDummyRunner::writeViewSection(std::ostream &file) const
	{
		const auto &view = m_stats.m_view;
		const auto writeKindCounts = [&file](const char *pName, const View::SViewStats::TKindCounts &counts)
		{
			file << ", \"" << pName << "\": {\"bot\": " << counts[View::SViewStats::Bot] << ", \"human\": " << counts[View::SViewStats::Human]
				<< ", \"monster\": " << counts[View::SViewStats::Monster] << '}';
		};
		file << ",\n  \"view\": {\"visible_samples\": " << view.m_visibleSamples;
		writeKindCounts("spawns", view.m_spawns);
		writeKindCounts("despawns", view.m_despawns);
		writeKindCounts("move_starts", view.m_moveStarts);
		writeKindCounts("move_stops", view.m_moveStops);
		writeKindCounts("visible_max", view.m_visibleMax);
		file << ", \"visible_mean\": {";
		const char *const ownerNames[]{"bot", "human", "monster"};
		for (size_t owner = 0; owner < View::SViewStats::KindCount; ++owner)
		{
			file << (owner == 0 ? "" : ", ") << '"' << ownerNames[owner] << "\": ";
			if (view.m_visibleSamples == 0)
			{
				file << "null";
			}
			else
			{
				file << static_cast<double>(view.m_visibleSum[owner]) / view.m_visibleSamples;
			}
		}
		const auto getInconsistencies = [&view](GameClientLib::EObservedInconsistency kind)
		{
			return view.m_inconsistencies[static_cast<size_t>(kind)];
		};
		file << "},\n    \"inconsistencies\": {\"duplicate_spawn\": " << getInconsistencies(GameClientLib::EObservedInconsistency::DuplicateSpawn)
			<< ", \"unknown_despawn\": " << getInconsistencies(GameClientLib::EObservedInconsistency::UnknownDespawn)
			<< ", \"unknown_move\": " << getInconsistencies(GameClientLib::EObservedInconsistency::UnknownMove)
			<< ", \"unknown_skill_caster\": " << getInconsistencies(GameClientLib::EObservedInconsistency::UnknownSkillCaster)
			<< ", \"unknown_skill_hit\": " << getInconsistencies(GameClientLib::EObservedInconsistency::UnknownSkillHit)
			<< ", \"unknown_hp_change\": " << getInconsistencies(GameClientLib::EObservedInconsistency::UnknownHpChange)
			<< "}, \"duplicate_nickname_visible\": " << view.m_duplicateNicknameVisible;
		file << ",\n    \"observer_drift_cm\": {\"count\": " << view.m_driftCount << ", \"exceeded\": " << view.m_driftExceeded;
		if (view.m_driftCount == 0)
		{
			file << ", \"mean\": null, \"p50\": null, \"p95\": null, \"p99\": null, \"max\": null";
		}
		else
		{
			file << ", \"mean\": " << view.m_driftSumCm / view.m_driftCount << ", \"p50\": " << view.GetDriftPercentileCm(50)
				<< ", \"p95\": " << view.GetDriftPercentileCm(95) << ", \"p99\": " << view.GetDriftPercentileCm(99)
				<< ", \"max\": " << view.m_driftMaxCm;
		}
		file << ", \"buckets\": [";
		const size_t bucketCount = view.m_driftBuckets.size();
		for (size_t index = 0; index < bucketCount; ++index)
		{
			file << (index == 0 ? "" : ", ") << "{\"le\": ";
			if (index < View::SViewStats::kDriftBucketUpperCm.size())
			{
				file << View::SViewStats::kDriftBucketUpperCm[index];
			}
			else
			{
				file << "null";
			}
			file << ", \"count\": " << view.m_driftBuckets[index] << '}';
		}
		file << "]}}";
	}

	void CDummyRunner::runClients(const ClientNetworkLib::SClientNetworkSettings &networkSettings, TClock::time_point deadline)
	{
		struct SAppWork
		{
			SDummyRunStats m_stats;
			std::vector<std::unique_ptr<CDummyClient>> m_clients;
			std::vector<SDummyRunStats> m_intervalSnapshots;	// 구간 경계마다 복사한 이 워커의 누적 통계
		};

		// 봇이 network를 참조하므로 network를 먼저 선언해 나중에 해제한다.
		ClientNetworkLib::CClientManager network;
		const size_t appWorkerCount = (std::min)(m_config.m_clientCount, m_config.m_appWorkerCount);
		std::vector<SAppWork> work;
		std::vector<std::thread> workers;
		try
		{
			// 집계의 스킬별 맵은 이동이 noexcept가 아니라 resize를 쓸 수 없다. 처음부터 크기를 정해 만든다.
			work = std::vector<SAppWork>(appWorkerCount);
			workers.reserve(appWorkerCount);
			m_appWorkers.resize(appWorkerCount);
			for (size_t index = 0; index < m_config.m_clientCount; ++index)
			{
				auto &batch = work[index % appWorkerCount];
				const DWORD botNumber = m_config.m_accountBase + static_cast<DWORD>(index);
				batch.m_clients.push_back(std::make_unique<CDummyClient>(network, m_config, batch.m_stats, botNumber));
				attachFeatures(*batch.m_clients.back(), batch.m_stats);
			}
		}
		catch (const std::exception &)
		{
			m_appWorkers.clear();
			m_stats.RecordFailure("client_storage_failed");
			return;
		}
		if (!network.Init(networkSettings))
		{
			m_appWorkers.clear();
			m_stats.RecordFailure("network_init_failed");
			return;
		}

		enum class ELaunch
		{
			Preparing,
			Start,
			Abort
		};
		std::atomic<ELaunch> launch{ELaunch::Preparing};
		// 구간 통계의 시작 시각. 워커를 깨우기 전에 정하고 워커는 깨어난 뒤에 읽는다.
		TClock::time_point intervalStart{};
		std::atomic<bool> hasFailed{false};
		std::mutex scheduleLock;
		TClock::time_point nextConnectInterval{};
		DWORD remainingConnectAttempts = 0;
		TClock::time_point nextDisconnectInterval{};
		DWORD remainingDisconnects = 0;
		bool isNextMixedAbrupt = false;
		const TMilliseconds connectInterval(m_config.m_connectIntervalMilliseconds);
		const TMilliseconds disconnectInterval(m_config.m_reconnect.m_disconnectIntervalMilliseconds);
		const TMilliseconds drainTimeout(m_config.m_drainTimeoutMilliseconds);
		const auto pause = [this]
			{
				std::this_thread::sleep_for(TMilliseconds(m_config.m_tickIntervalMilliseconds));
			};

		// 모든 앱 워커가 주기마다 같은 접속 시도 한도를 나눠 쓴다.
		const auto tryStartConnection = [&](CDummyClient &client)
			{
				std::lock_guard lock(scheduleLock);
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

		// 모든 앱 워커가 주기마다 같은 끊기 한도를 나눠 쓴다. 한도를 얻으면 끊는 방식(강제 종료 여부)을 정해 돌려준다.
		const auto tryTakeDisconnect = [&](bool &outIsAbrupt)
			{
				std::lock_guard lock(scheduleLock);
				const auto now = TClock::now();
				if (hasFailed || now >= deadline)
				{
					return false;
				}
				if (now >= nextDisconnectInterval)
				{
					nextDisconnectInterval = now + disconnectInterval;
					remainingDisconnects = m_config.m_reconnect.m_disconnectCountPerInterval;
				}
				if (remainingDisconnects == 0)
				{
					return false;
				}
				--remainingDisconnects;
				switch (m_config.m_reconnect.m_disconnectMode)
				{
				case Config::EDisconnectMode::Graceful:
					outIsAbrupt = false;
					break;
				case Config::EDisconnectMode::Abrupt:
					outIsAbrupt = true;
					break;
				case Config::EDisconnectMode::Mixed:
					outIsAbrupt = isNextMixedAbrupt;
					isNextMixedAbrupt = !isNextMixedAbrupt;
					break;
				}
				return true;
			};

		const auto runWorker = [&](size_t workerIndex) noexcept
			{
				launch.wait(ELaunch::Preparing);
				if (launch.load() == ELaunch::Abort)
				{
					return;
				}
				auto &[stats, clients, intervalSnapshots] = work[workerIndex];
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
				const auto hasPendingWork = [&]
					{
						return std::any_of(clients.begin(), clients.end(), [](const auto &upClient)
							{
								return upClient->HasPendingWork();
							});
					};
				const auto hasActiveClients = [&]
					{
						return std::any_of(clients.begin(), clients.end(), [](const auto &upClient)
							{
								return upClient->IsActive();
							});
					};

				// 재접속은 종료 이벤트까지 처리한 봇만 다시 접속한다. 끊을 봇은 다음 차례부터 돌아가며 고른다.
				const auto reconnectClients = [&]
					{
						for (auto &upClient : clients)
						{
							if (upClient->CanReconnectNow() && !tryStartConnection(*upClient))
							{
								return;
							}
						}
					};
				const size_t clientCount = clients.size();
				size_t nextDisconnect = 0;
				const auto disconnectClients = [&]
					{
						if (m_config.m_reconnect.m_disconnectCountPerInterval == 0)
						{
							return;
						}
						for (size_t visited = 0; visited < clientCount; ++visited)
						{
							// 한도가 없으면 현재 후보에서 멈춘다. 부적격이거나 실제로 끊었을 때만 다음 봇으로 넘어가 모든 봇을 돌아가며 끊는다.
							auto &client = *clients[nextDisconnect];
							if (!client.CanDisconnectForReconnect())
							{
								nextDisconnect = (nextDisconnect + 1) % clientCount;
								continue;
							}
							bool isAbrupt = false;
							if (!tryTakeDisconnect(isAbrupt))
							{
								return;
							}
							client.DisconnectForReconnect(isAbrupt);
							nextDisconnect = (nextDisconnect + 1) % clientCount;
						}
					};

				size_t nextConnect = 0;
				auto nextIntervalTime = intervalStart + kIntervalPeriod;
				while (!hasFailed && TClock::now() < deadline)
				{
					pump();
					if (TClock::now() >= nextIntervalTime)
					{
						intervalSnapshots.push_back(stats);
						nextIntervalTime += kIntervalPeriod;
					}
					while (nextConnect < clients.size() && tryStartConnection(*clients[nextConnect]))
					{
						++nextConnect;
					}
					reconnectClients();
					disconnectClients();
					if (!hasFailed)
					{
						pause();
					}
				}

				// 새 접속과 새 요청은 멈추고, 입장 중인 봇은 Ready나 실패까지, Ready인 봇은 미응답 요청이 0이 될 때까지 처리한다.
				// 미응답이 0이면 이동 중이어도 닫는다.
				for (auto &upClient : clients)
				{
					upClient->BeginDrain();
				}
				const auto drainDeadline = TClock::now() + drainTimeout;
				while (!hasFailed && hasPendingWork() && TClock::now() < drainDeadline)
				{
					pump();
					pause();
				}
				if (!hasFailed && hasPendingWork())
				{
					stats.RecordFailure("drain_timeout");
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
					stats.RecordFailure("terminal_timeout");
				}
				result.m_readyCount = stats.m_firstReady;
				result.m_terminalCount = stats.m_phaseEntries[static_cast<size_t>(EDummyPhase::Terminal)];
			};

		try
		{
			for (size_t workerIndex = 0; workerIndex < work.size(); ++workerIndex)
			{
				workers.emplace_back(runWorker, workerIndex);
			}
			intervalStart = TClock::now();
			launch.store(ELaunch::Start);
		}
		catch (const std::exception &)
		{
			m_stats.RecordFailure("app_worker_start_failed");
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
		// 경계를 덜 지난 워커(먼저 끝난 워커)는 최종 통계로 채운다.
		size_t intervalCount = 0;
		for (const auto &batch : work)
		{
			intervalCount = (std::max)(intervalCount, batch.m_intervalSnapshots.size());
		}
		m_intervalTotals.resize(intervalCount);
		for (size_t index = 0; index < intervalCount; ++index)
		{
			for (const auto &batch : work)
			{
				const bool hasSnapshot = index < batch.m_intervalSnapshots.size();
				m_intervalTotals[index].Merge(hasSnapshot ? batch.m_intervalSnapshots[index] : batch.m_stats);
			}
		}
		network.Stop();
	}

	void CDummyRunner::writeIntervalsSection(std::ostream &file) const
	{
		file << ",\n  \"interval_seconds\": " << kIntervalPeriod.count() << ",\n  \"intervals\": [";
		const SDummyRunStats empty;
		const size_t intervalCount = m_intervalTotals.size() + 1;
		for (size_t index = 0; index < intervalCount; ++index)
		{
			const SDummyRunStats &previous = index == 0 ? empty : m_intervalTotals[index - 1];
			const bool isLast = index == m_intervalTotals.size();
			const SDummyRunStats &current = isLast ? m_stats : m_intervalTotals[index];
			const Skill::SPerSkillStats skill = SumSkills(current.m_skill);
			const Skill::SPerSkillStats previousSkill = SumSkills(previous.m_skill);
			const UINT64 skillResponded = skill.m_approved + skill.m_rejected - previousSkill.m_approved - previousSkill.m_rejected;
			const UINT64 skillTime = current.m_skill.m_responseTimeSumMicroseconds - previous.m_skill.m_responseTimeSumMicroseconds;
			const UINT64 moveResponded = current.m_move.m_responded - previous.m_move.m_responded;
			const UINT64 moveTime = current.m_move.m_responseTimeSumMicroseconds - previous.m_move.m_responseTimeSumMicroseconds;
			const UINT64 visibleSamples = current.m_view.m_visibleSamples - previous.m_view.m_visibleSamples;
			const auto visibleMean = [&](size_t kind)
				{
					const UINT64 sum = current.m_view.m_visibleSum[kind] - previous.m_view.m_visibleSum[kind];
					return visibleSamples == 0 ? 0.0 : static_cast<double>(sum) / static_cast<double>(visibleSamples);
				};
			const auto meanMilliseconds = [](UINT64 sumMicroseconds, UINT64 count)
				{
					constexpr double kMicrosecondsPerMillisecond = 1000.0;
					return count == 0 ? 0.0
						: static_cast<double>(sumMicroseconds) / kMicrosecondsPerMillisecond / static_cast<double>(count);
				};
			const size_t ready = static_cast<size_t>(EDummyPhase::Ready);
			// end_s는 실행 시작부터 구간 끝까지의 초다. 마지막 구간은 경계가 아니라 실행 끝이라 null이다.
			file << (index == 0 ? "\n    " : ",\n    ") << "{\"end_s\": ";
			if (isLast)
			{
				file << "null";
			}
			else
			{
				file << (index + 1) * static_cast<size_t>(kIntervalPeriod.count());
			}
			file << ", \"ready_entries\": " << current.m_phaseEntries[ready] - previous.m_phaseEntries[ready]
				<< ", \"skill_requested\": " << skill.m_requested - previousSkill.m_requested
				<< ", \"skill_responded\": " << skillResponded
				<< ", \"skill_resp_mean_ms\": " << meanMilliseconds(skillTime, skillResponded) << ", \"skill_resp_p99_ms\": ";
			WriteIntervalPercentile(file, Skill::SSkillStats::kResponseTimeBucketUpperMicroseconds,
				current.m_skill.m_responseTimeBuckets, previous.m_skill.m_responseTimeBuckets, 99, 0);
			file << ", \"kills\": " << current.m_skill.m_kills - previous.m_skill.m_kills
				<< ", \"move_requested\": " << current.m_move.m_requested - previous.m_move.m_requested
				<< ", \"move_responded\": " << moveResponded
				<< ", \"move_resp_mean_ms\": " << meanMilliseconds(moveTime, moveResponded) << ", \"move_resp_p99_ms\": ";
			WriteIntervalPercentile(file, Move::SMoveStats::kResponseTimeBucketUpperMicroseconds,
				current.m_move.m_responseTimeBuckets, previous.m_move.m_responseTimeBuckets, 99, 0);
			file << ", \"visible_bot_mean\": " << visibleMean(View::SViewStats::Bot)
				<< ", \"visible_monster_mean\": " << visibleMean(View::SViewStats::Monster)
				<< ", \"drift_count\": " << current.m_view.m_driftCount - previous.m_view.m_driftCount
				<< ", \"drift_exceeded\": " << current.m_view.m_driftExceeded - previous.m_view.m_driftExceeded
				<< ", \"reconnect_started\": " << current.m_reconnectStarted - previous.m_reconnectStarted
				<< ", \"reconnect_ready\": " << current.m_reconnectReady - previous.m_reconnectReady
				<< ", \"reconnect_failures\": " << current.m_reconnectFailures - previous.m_reconnectFailures
				<< ", \"abandoned\": " << current.m_move.m_abandoned + current.m_skill.m_abandoned
					- previous.m_move.m_abandoned - previous.m_skill.m_abandoned
				<< ", \"failures\": " << current.m_failureCount - previous.m_failureCount << '}';
		}
		file << "]";
	}

	bool CDummyRunner::writeRunSummary(const std::filesystem::path &path, const std::string &runId,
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
			<< ", \"run_duration_ms\": " << m_config.m_runDurationMilliseconds
			<< ", \"move\": {\"enabled\": " << (m_config.m_move.m_isEnabled ? "true" : "false")
			<< ", \"min_distance_cm\": " << m_config.m_move.m_minDistanceCm << ", \"max_distance_cm\": " << m_config.m_move.m_maxDistanceCm
			<< ", \"decision_interval_ms\": " << m_config.m_move.m_decisionIntervalMilliseconds
			<< ", \"redirect_probability_bps\": " << m_config.m_move.m_redirectProbabilityBps
			<< ", \"stop_probability_bps\": " << m_config.m_move.m_stopProbabilityBps
			<< ", \"idle_min_ms\": " << m_config.m_move.m_idleMinMilliseconds
			<< ", \"idle_max_ms\": " << m_config.m_move.m_idleMaxMilliseconds
			<< ", \"self_speed_percent\": " << m_config.m_move.m_selfSpeedPercent
			<< ", \"area_radius_cm\": " << m_config.m_move.m_areaRadiusCm << "}"
			<< ", \"field_map_id\": " << m_config.m_fieldMapId
			<< ", \"revive_in_place\": " << (m_config.m_isRevivedInPlace ? "true" : "false")
			<< ", \"test_mode\": \"" << Config::kTestModeNames[static_cast<size_t>(m_config.m_testMode)] << '"'
			<< ", \"hunt\": {\"enabled\": " << (m_config.m_hunt.m_isEnabled ? "true" : "false")
			<< ", \"target_search_interval_ms\": " << m_config.m_hunt.m_targetSearchIntervalMilliseconds << ", \"skill_ids\": [";
		for (size_t index = 0; index < m_config.m_hunt.m_skillIds.size(); ++index)
		{
			file << (index == 0 ? "" : ", ") << m_config.m_hunt.m_skillIds[index];
		}
		file << "]}"
			<< ", \"reconnect\": {\"disconnect_interval_ms\": " << m_config.m_reconnect.m_disconnectIntervalMilliseconds
			<< ", \"disconnect_count_per_interval\": " << m_config.m_reconnect.m_disconnectCountPerInterval
			<< ", \"disconnect_mode\": \"" << Config::kDisconnectModeNames[static_cast<size_t>(m_config.m_reconnect.m_disconnectMode)] << '"'
			<< "}, \"view\": {\"enabled\": " << (m_config.m_view.m_isEnabled ? "true" : "false")
			<< ", \"observer_drift_check\": " << (m_config.m_view.m_isObserverDriftChecked ? "true" : "false")
			<< ", \"observer_drift_limit_cm\": " << m_config.m_view.m_observerDriftLimitCm
			<< "}},\n  \"stages\": {";
		const size_t phaseCount = kDummyPhaseNames.size();
		for (size_t index = 1; index < phaseCount; ++index)
		{
			file << (index == 1 ? "" : ", ") << '"' << kDummyPhaseNames[index] << "\": " << m_stats.m_phaseEntries[index];
		}
		const auto &move = m_stats.m_move;
		constexpr double kPerThousand = 1000.0;
		file << "},\n  \"move\": {\"requested\": " << move.m_requested << ", \"redirected\": " << move.m_redirected
			<< ", \"stopped\": " << move.m_stopped
			<< ", \"arrived\": " << move.m_arrived << ", \"responded\": " << move.m_responded << ", \"rejected\": " << move.m_rejected
			<< ", \"rejected_by_death\": " << move.m_rejectedByDeath
			<< ", \"unexpected_responses\": " << move.m_unexpectedResponses << ", \"unanswered\": " << move.m_unanswered
			<< ", \"abandoned\": " << move.m_abandoned
			<< ", \"sync_received\": " << move.m_syncReceived << ", \"sync_applied\": " << move.m_syncApplied
			<< ", \"sync_per_1000_moves\": ";
		if (move.m_requested == 0)
		{
			file << "null";
		}
		else
		{
			file << move.m_syncReceived * kPerThousand / move.m_requested;
		}
		file << ",\n    \"response_time_ms\": {\"count\": " << move.m_responded;
		if (move.m_responded == 0)
		{
			file << ", \"mean\": null, \"p50\": null, \"p95\": null, \"p99\": null, \"max\": null";
		}
		else
		{
			constexpr double kMicrosecondsPerMillisecond = 1000.0;
			file << ", \"mean\": " << move.m_responseTimeSumMicroseconds / kMicrosecondsPerMillisecond / move.m_responded
				<< ", \"p50\": " << move.GetResponseTimePercentileMicroseconds(50) / kMicrosecondsPerMillisecond
				<< ", \"p95\": " << move.GetResponseTimePercentileMicroseconds(95) / kMicrosecondsPerMillisecond
				<< ", \"p99\": " << move.GetResponseTimePercentileMicroseconds(99) / kMicrosecondsPerMillisecond
				<< ", \"max\": " << move.m_responseTimeMaxMicroseconds / kMicrosecondsPerMillisecond;
		}
		file << "},\n    \"sync_distance_cm\": {\"count\": " << move.m_syncReceived;
		if (move.m_syncReceived == 0)
		{
			file << ", \"mean\": null, \"max\": null";
		}
		else
		{
			file << ", \"mean\": " << move.m_syncDistanceSumCm / move.m_syncReceived << ", \"max\": " << move.m_syncDistanceMaxCm;
		}
		file << ", \"buckets\": [";
		const size_t bucketCount = move.m_syncDistanceBuckets.size();
		for (size_t index = 0; index < bucketCount; ++index)
		{
			file << (index == 0 ? "" : ", ") << "{\"le\": ";
			if (index < Move::SMoveStats::kSyncDistanceBucketUpperCm.size())
			{
				file << Move::SMoveStats::kSyncDistanceBucketUpperCm[index];
			}
			else
			{
				file << "null";
			}
			file << ", \"count\": " << move.m_syncDistanceBuckets[index] << '}';
		}
		file << "]}},\n  \"reconnect\": {\"first_ready\": " << m_stats.m_firstReady
			<< ", \"graceful_disconnects\": " << m_stats.m_gracefulDisconnects
			<< ", \"abrupt_disconnects\": " << m_stats.m_abruptDisconnects
			<< ", \"started\": " << m_stats.m_reconnectStarted << ", \"ready\": " << m_stats.m_reconnectReady
			<< ", \"failures\": " << m_stats.m_reconnectFailures << "}";
		writeViewSection(file);
		const auto &hunt = m_stats.m_hunt;
		const auto &skillStats = m_stats.m_skill;
		const Skill::SPerSkillStats total = SumSkills(skillStats);
		const UINT64 responded = total.m_approved + total.m_rejected;
		file << ",\n  \"hunt\": {\"targets\": " << hunt.m_targets << ", \"follows\": " << hunt.m_follows
			<< ", \"skill_requested\": " << total.m_requested
			<< ", \"skill_approved\": " << total.m_approved << ", \"unanswered\": " << skillStats.m_unanswered
			<< ", \"abandoned\": " << skillStats.m_abandoned << ", \"hits\": " << total.m_hits << ", \"damage\": " << total.m_damage
			<< ", \"kills\": " << skillStats.m_kills << ", \"unexpected\": " << skillStats.m_unexpectedResponses
			<< ", \"response_time_us\": {\"avg\": " << (responded == 0 ? 0 : skillStats.m_responseTimeSumMicroseconds / responded)
			<< ", \"max\": " << skillStats.m_responseTimeMaxMicroseconds << ", \"p99_ms\": ";
		const Skill::SSkillStats noSkill;
		WriteIntervalPercentile(file, Skill::SSkillStats::kResponseTimeBucketUpperMicroseconds, skillStats.m_responseTimeBuckets,
			noSkill.m_responseTimeBuckets, 99, skillStats.m_responseTimeMaxMicroseconds);
		file << "}, \"skills\": {";
		// 설정 목록 순서로 쓴다. 한 번도 쓰지 못한 스킬도 0으로 남긴다.
		for (size_t index = 0; index < m_config.m_hunt.m_skillIds.size(); ++index)
		{
			const std::uint32_t skillId = m_config.m_hunt.m_skillIds[index];
			const auto found = skillStats.m_skills.find(skillId);
			const Skill::SPerSkillStats skill = found != skillStats.m_skills.end() ? found->second : Skill::SPerSkillStats{};
			file << (index == 0 ? "" : ", ") << "\"" << skillId << "\": {\"requested\": " << skill.m_requested
				<< ", \"approved\": " << skill.m_approved << ", \"rejected\": " << skill.m_rejected
				<< ", \"hits\": " << skill.m_hits << ", \"damage\": " << skill.m_damage << "}";
		}
		file << "}}";
		const auto count = [this](GameData::EResultCode result) { return m_stats.m_skill.m_rejections[static_cast<size_t>(result)]; };
		file << ",\n  \"skill_rejections\": {"
			<< "\"Rejected\": " << count(GameData::EResultCode::Rejected)
			<< ", \"UnknownSkill\": " << count(GameData::EResultCode::UnknownSkill)
			<< ", \"SkillCooldown\": " << count(GameData::EResultCode::SkillCooldown)
			<< ", \"SkillOutOfRange\": " << count(GameData::EResultCode::SkillOutOfRange) << "}";
		writeIntervalsSection(file);
		file << ",\n  \"deaths\": " << m_stats.m_deaths << ",\n  \"revives\": " << m_stats.m_revives;
		file << ",\n  \"max_tick_events\": " << m_stats.m_maxTickEvents;
		file << ",\n  \"failure_count\": " << m_stats.m_failureCount << ",\n  \"failures\": [";
		for (size_t index = 0; index < m_stats.m_failureCount && index < m_stats.m_failures.size(); ++index)
		{
			const auto &failure = m_stats.m_failures[index];
			const std::wstring loginId = failure.m_botNumber == 0 ? L"" : CDummyClient::MakeLoginId(m_config.m_botPrefix,
				failure.m_botNumber);
			file << (index == 0 ? "" : ", ") << "{\"reason\": \"" << failure.m_pReason
				<< "\", \"bot\": \"" << ToAsciiString(loginId)
				<< "\", \"phase\": \"" << kDummyPhaseNames[static_cast<size_t>(failure.m_phase)] << "\", \"error\": " << failure.m_error
				<< ", \"detail\": " << failure.m_detail << '}';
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
		if (const char *pError = Config::SDummyClientConfig::Load(directory / L"DummyClientConfig.conf", networkSettings, m_config))
		{
			m_stats.RecordFailure(pError);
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
				m_stats.RecordFailure("game_data_load_failed");
				exitCode = 2;
			}
			else if (std::any_of(m_config.m_hunt.m_skillIds.begin(), m_config.m_hunt.m_skillIds.end(), [](std::uint32_t skillId)
				{
					return GameData::Client::Skill::CSkillTable::Find(skillId) == nullptr;
				}))
			{
				m_stats.RecordFailure("config_hunt_skill_unknown");
				exitCode = 2;
			}
		}
		if (exitCode == 0)
		{
			runClients(networkSettings, processStart + TMilliseconds(m_config.m_runDurationMilliseconds));
			// 완료 기준은 전원 Ready다. 실행 기한 안에 접속하지 못한 봇도 미도달로 실패 처리한다.
			if (m_stats.m_firstReady < m_config.m_clientCount)
			{
				m_stats.RecordFailure("ready_count_short");
			}
			// 정리 후에도 응답을 받지 못한 이동 요청이 남았으면 실패다.
			if (m_stats.m_move.m_unanswered != 0)
			{
				m_stats.RecordFailure("move_response_missing");
			}
			// 스킬 거절은 실패가 아니지만, 응답이 없는 요청은 실패다.
			if (m_stats.m_skill.m_unanswered != 0)
			{
				m_stats.RecordFailure("skill_response_missing");
			}
			exitCode = m_stats.m_failureCount == 0 ? 0 : 1;
		}
		if (!writeRunSummary(report, runId, networkSettings, start, exitCode))
		{
			g_pLogger->WriteLogConsole(ELogLevel::Error, L"event=report_write_failed | 결과 파일을 저장하지 못했습니다: %ls",
				report.c_str());
			return 1;
		}
		g_pLogger->WriteLogConsole(exitCode == 0 ? ELogLevel::Info : ELogLevel::Error,
			L"event=dummy_finished exit_code=%d ready=%llu clients=%lu failures=%llu | 더미 실행을 종료했습니다.", exitCode,
			m_stats.m_phaseEntries[static_cast<size_t>(EDummyPhase::Ready)], m_config.m_clientCount, m_stats.m_failureCount);
		return exitCode;
	}
}
