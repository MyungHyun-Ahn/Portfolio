#include "ContentsRuntimeLibPch.h"
#include "IContents.h"
#include "CContentsHandle.h"
#include "CContentsRuntime.h"
#include "CContentsScheduler.h"
#include "DelegatePolicies/CPersistentOverloadDelegatePolicy.h"

namespace ContentsRuntimeLib
{
	// 엔트리가 끝낸 방문의 시간과 횟수를 함께 보관한다.
	struct SEntryTiming final : MHLib::utils::IExecutionTimeSink
	{
		// m_workLock 아래에서 방문 시간과 방문 한 건을 기록한다.
		void Record(std::chrono::steady_clock::duration elapsed) noexcept override
		{
			m_totalTime += elapsed;
			++m_visitCount;
		}

		std::chrono::steady_clock::duration m_totalTime{};
		std::size_t m_visitCount = 0;
	};

	struct CContentsRuntime::SEntry
	{
		std::unique_ptr<IContents> 				m_upContents;
		bool 									m_usesFrame;
		std::chrono::steady_clock::time_point 	m_nextFrameTime;
		SWorker 								*m_pDelegateWorker = nullptr;

		SEntryTiming 							m_timing;
		bool 									m_didRequestDelegate = false;
	};

	struct CContentsRuntime::SWorker
	{
		explicit SWorker(std::size_t index) noexcept
			: m_index(index)
		{
		}

		// m_workers에서의 번호. 로그에 쓴다.
		const std::size_t 	m_index;
		// 실행 목록·인계 큐, 인계 요청과 워커 종료 상태, 엔트리 방문 누계를 보호한다.
		std::mutex 			m_workLock;
		std::list<SEntry> 	m_entries;
		std::list<SEntry> 	m_delegateQueue;
		std::thread 		m_thread;
		bool 				m_isStopping = false;

		std::binary_semaphore 	m_wakeSignal{0};
		std::atomic<bool> 		m_wakePending = false;

		// 대기 전에도 신호를 남기고, 아직 소비하지 않은 신호와 합친다.
		void SignalWork() noexcept
		{
			if (!m_wakePending.exchange(true))
				m_wakeSignal.release();
		}
	};

	struct SCompletionMailbox
	{
		explicit SCompletionMailbox(const CContentsRuntime &runtime)
			: m_pRuntime(&runtime)
		{
		}

		// 담당 워커가 없거나 해제 중이면 새 완료를 받지 않는다.
		std::mutex 							m_completionLock;
		std::deque<std::function<void()>> 	m_completionQueue;
		const CContentsRuntime *const 		m_pRuntime;
		CContentsRuntime::SWorker 			*m_pWorker = nullptr;
		bool 								m_isRetiring = false;
	};

	CContentsRuntime::CContentsRuntime(std::size_t workerCount, std::chrono::milliseconds frameInterval,
		DelegatePolicies::EDelegatePolicy delegatePolicy)
		: m_frameInterval(frameInterval)
		, m_delegatePolicy(delegatePolicy)
	{
		m_workers.reserve(workerCount);
		for (std::size_t i = 0; i < workerCount; ++i)
			m_workers.push_back(std::make_unique<SWorker>(i));
	}

	CContentsRuntime::~CContentsRuntime()
	{
		Stop();
	}

	bool CContentsRuntime::RegisterContents(std::unique_ptr<IContents> upContents, bool usesFrame,
		std::optional<std::size_t> workerIndex)
	{
		// mailbox의 생성을 registrationLock 이전으로 뺀다.
		auto spMailbox = std::make_shared<SCompletionMailbox>(*this);
		if (!upContents)
			return false;
		upContents->m_spMailbox = std::move(spMailbox);

		// 1. registrationLock
		std::lock_guard registrationLock(m_registrationLock);
		// #1 : 등록 가능 여부 확인
		if (m_state == EState::Stopped || m_workers.empty())
			return false;

		// #2 : 워커 선택
		// 	- workerIndex를 전달하면 그 워커로 배정
		const ContentsInstanceId instanceId = upContents->GetInstanceId();
		if (m_routes.contains(instanceId) || (workerIndex && *workerIndex >= m_workers.size()))
			return false;

		// 	- 전달하지 않으면 편입 대기를 포함한 등록 수가 가장 적은 워커로 배정
		std::size_t selectedIndex = workerIndex.value_or(0);
		if (!workerIndex)
		{
			std::size_t minEntryCount = std::numeric_limits<std::size_t>::max();
			for (std::size_t index = 0; index < m_workers.size(); ++index)
			{
				SWorker &worker = *m_workers[index];
				// 2. workLock - 워커별로 잡았다 놓는다.
				std::lock_guard workLock(worker.m_workLock);
				const auto entryCount = worker.m_entries.size() + worker.m_delegateQueue.size();
				if (entryCount < minEntryCount)
				{
					selectedIndex = index;
					minEntryCount = entryCount;
				}
			}
		}
		SWorker *pWorker = m_workers[selectedIndex].get();

		const bool isRunning = m_state == EState::Running;
		using Clock = std::chrono::steady_clock;
		const auto now = Clock::now();
		if (isRunning && m_frameInterval >= std::chrono::duration_cast<std::chrono::milliseconds>(Clock::time_point::max() - now))
			return false;

		// #3 : 노드와 경로 등록에 필요한 할당을 마친 뒤 실행 목록에 게시한다.
		std::list<SEntry> pending;
		auto &entry = pending.emplace_back();
		// 2. workLock
		std::lock_guard workLock(pWorker->m_workLock);
		m_routes.emplace(instanceId, SRoute{&entry, pWorker});
		entry.m_upContents = std::move(upContents);
		entry.m_usesFrame = usesFrame;

		if (isRunning)
		{
			entry.m_nextFrameTime = now + m_frameInterval;
			auto &mailbox = *entry.m_upContents->m_spMailbox;
			// 3. completionLock
			std::lock_guard completionLock(mailbox.m_completionLock);
			mailbox.m_pWorker = pWorker;
		}
		pWorker->m_entries.splice(pWorker->m_entries.end(), pending);
		if (isRunning)
			pWorker->SignalWork();

		if (auto *pLogger = MHLib::utils::g_pLogger)
		{
			pLogger->WriteLog(MHLib::utils::ELogLevel::Info, L"ContentsRuntime", 0, std::source_location::current(),
				L"event=contents_registered instance_id=%llu worker=%zu | 콘텐츠를 워커에 등록했습니다.", instanceId, selectedIndex);
		}
		return true;
	}

	bool CContentsRuntime::RequestUnregisterContents(ContentsInstanceId instanceId)
	{
		// 1. registrationLock
		std::lock_guard registrationLock(m_registrationLock);
		const auto route = m_routes.find(instanceId);
		if (m_state != EState::Running || route == m_routes.end() || route->second.m_isRetiring)
			return false;

		auto &mailbox = *route->second.m_pEntry->m_upContents->m_spMailbox;
		// 2. completionLock
		// 새 완료 접수를 닫는다. 담당 워커는 이미 접수된 완료를 모두 처리해 큐가 비면 파괴한다.
		std::lock_guard completionLock(mailbox.m_completionLock);
		route->second.m_isRetiring = true;
		mailbox.m_isRetiring = true;
		mailbox.m_pWorker->SignalWork();
		return true;
	}

	bool CContentsRuntime::Start() noexcept
	{
		// 인계 스케줄러도 콘텐츠다. 등록 락을 잡기 전에 일반 등록 경로로 넣는다.
		// 평가 주기 1초: 과부하 발견에 2구간, 관찰 10초에 10구간을 쓴다(정책 기본값).
		if (m_delegatePolicy == DelegatePolicies::EDelegatePolicy::PersistentOverload)
		{
			constexpr std::chrono::milliseconds kEvaluationInterval{1000};
			auto upScheduler = std::make_unique<CContentsScheduler>(kDelegateSchedulerInstanceId, *this, kEvaluationInterval,
				DelegatePolicies::CPersistentOverloadDelegatePolicy(DelegatePolicies::SPersistentOverloadSettings{}));
			if (!RegisterContents(std::move(upScheduler), true))
			{
				return false;
			}
		}

		// 1. registrationLock
		std::lock_guard registrationLock(m_registrationLock);
		using Clock = std::chrono::steady_clock;
		const auto now = Clock::now();
		if (m_state != EState::Registering || m_workers.empty() || m_frameInterval.count() <= 0
			|| m_frameInterval >= std::chrono::duration_cast<std::chrono::milliseconds>(Clock::time_point::max() - now))
			return false;

		for (const auto &upWorker : m_workers)
		{
			for (auto &entry : upWorker->m_entries)
			{
				entry.m_nextFrameTime = now + m_frameInterval;
				auto &mailbox = *entry.m_upContents->m_spMailbox;
				// 2. completionLock
				std::lock_guard completionLock(mailbox.m_completionLock);
				mailbox.m_pWorker = upWorker.get();
			}
		}

		for (const auto &upWorker : m_workers)
			upWorker->m_thread = std::thread(&CContentsRuntime::workerMain, this, std::ref(*upWorker));
		m_state = EState::Running;
		return true;
	}

	void CContentsRuntime::Stop()
	{
		{
			// 1. m_registrationLock
			std::lock_guard registrationLock(m_registrationLock);
			if (m_state != EState::Running)
				return;

			m_state = EState::Stopped;
			// 인계 게시를 막은 상태에서 모든 접수를 닫은 뒤 워커에 종료를 전달한다.
			for (const auto &[instanceId, route] : m_routes)
			{
				auto &mailbox = *route.m_pEntry->m_upContents->m_spMailbox;
				std::lock_guard completionLock(mailbox.m_completionLock);
				mailbox.m_pWorker = nullptr;
			}
			for (const auto &upWorker : m_workers)
			{
				{
					std::lock_guard workLock(upWorker->m_workLock);
					upWorker->m_isStopping = true;
				}

				upWorker->SignalWork();
			}
		}

		for (const auto &upWorker : m_workers)
			upWorker->m_thread.join();

		// 마지막 틱을 전제로 하지 않는다. 아직 파괴되지 않은 해제를 join 뒤 정리한다.
		std::list<SEntry> retired;
		{
			// 1. m_registrationLock
			std::lock_guard registrationLock(m_registrationLock);
			for (const auto &upWorker : m_workers)
			{
				for (auto next = upWorker->m_entries.begin(); next != upWorker->m_entries.end();)
				{
					const auto entry = next++;
					if (m_routes.find(entry->m_upContents->GetInstanceId())->second.m_isRetiring)
						retired.splice(retired.end(), upWorker->m_entries, entry);
				}
			}

			for (const auto &entry : retired)
				m_routes.erase(entry.m_upContents->GetInstanceId());
		}
	}

	CContentsHandle CContentsRuntime::GetContentsHandle(ContentsInstanceId instanceId)
	{
		CContentsHandle handle;
		std::lock_guard registrationLock(m_registrationLock);
		if (m_state != EState::Stopped)
		{
			const auto route = m_routes.find(instanceId);
			if (route != m_routes.end() && !route->second.m_isRetiring)
				handle = route->second.m_pEntry->m_upContents->GetContentsHandle();
		}
		return handle;
	}

	bool CContentsRuntime::PostCompletion(const CContentsHandle &handle, std::function<void()> completion)
	{
		if (!completion)
			return false;

		auto spMailbox = handle.m_wpMailbox.lock();
		if (!spMailbox)
			return false;

		// 1. completionLock
		std::lock_guard completionLock(spMailbox->m_completionLock);
		if (spMailbox->m_pWorker == nullptr || spMailbox->m_isRetiring || spMailbox->m_pRuntime != this)
			return false;

		spMailbox->m_completionQueue.emplace_back(std::move(completion));
		// 닫기나 인계가 담당 워커를 바꾸기 전에 신호를 남긴다.
		spMailbox->m_pWorker->SignalWork();
		return true;
	}

	bool CContentsRuntime::RequestDelegate(ContentsInstanceId instanceId, std::size_t destinationWorkerIndex)
	{
		// 1. m_registrationLock
		std::lock_guard registrationLock(m_registrationLock);
		if (m_state != EState::Running || destinationWorkerIndex >= m_workers.size())
			return false;

		const auto route = m_routes.find(instanceId);
		if (route == m_routes.end() || route->second.m_isRetiring)
			return false;

		const SRoute &target = route->second;
		SWorker *pDestination = m_workers[destinationWorkerIndex].get();
		if (target.m_pWorker == pDestination)
			return false;
		{
			// 2. workLock
			std::lock_guard workLock(target.m_pWorker->m_workLock);
			if (target.m_pEntry->m_pDelegateWorker != nullptr)
				return false;
			target.m_pEntry->m_pDelegateWorker = pDestination;
			target.m_pEntry->m_didRequestDelegate = true;
		}
		target.m_pWorker->SignalWork();
		return true;
	}

	SEntryTimings CContentsRuntime::TakeEntryTimings()
	{
		std::lock_guard registrationLock(m_registrationLock);
		SEntryTimings timings{m_workers.size(), {}};
		timings.m_entries.reserve(m_routes.size());
		for (std::size_t i = 0; i < m_workers.size(); ++i)
		{
			auto &worker = *m_workers[i];
			std::lock_guard workLock(worker.m_workLock);
			for (auto &entry : worker.m_entries)
			{
				const bool isDelegating = entry.m_pDelegateWorker != nullptr;
				// 편입이 끝난 뒤의 첫 표본까지 배정 전환으로 표시한다.
				const bool didRequestDelegate = isDelegating || std::exchange(entry.m_didRequestDelegate, false);
				timings.m_entries.push_back({entry.m_upContents->GetInstanceId(), i, std::exchange(entry.m_timing.m_totalTime, {}),
					std::exchange(entry.m_timing.m_visitCount, 0), isDelegating, didRequestDelegate});
			}

			// 편입 대기 중인 엔트리도 인계 중으로 표시해 목적지를 빈 워커로 오인하지 않게 한다.
			for (auto &entry : worker.m_delegateQueue)
			{
				timings.m_entries.push_back({entry.m_upContents->GetInstanceId(), i, std::exchange(entry.m_timing.m_totalTime, {}),
					std::exchange(entry.m_timing.m_visitCount, 0), true, entry.m_didRequestDelegate});
			}
		}

		return timings;
	}

	void CContentsRuntime::workerMain(SWorker &worker)
	{
		if (auto *pLogger = MHLib::utils::g_pLogger)
		{
			pLogger->RegisterLogProducer();
		}
		runWorker(worker);
	}

	// 함수의 크기가 커지긴 했지만, 그냥 두는 것이 락 순서 파악에 도움이 되기 때문에 그냥 둔다.
	void CContentsRuntime::runWorker(SWorker &worker)
	{
		using Clock = std::chrono::steady_clock;
		const auto frameInterval = std::chrono::duration_cast<Clock::duration>(m_frameInterval);
		// 1. workLock
		std::unique_lock workLock(worker.m_workLock);
		while (true)
		{
			// workLock이 걸린 상태에서 자신에게 온 Entry를 받는다.
			for (auto &entry : worker.m_delegateQueue)
				entry.m_pDelegateWorker = nullptr;

			worker.m_entries.splice(worker.m_entries.end(), worker.m_delegateQueue);

			bool didWork = false;
			auto nextWakeTime = Clock::time_point::max();
			for (auto next = worker.m_entries.begin(); next != worker.m_entries.end();)
			{
				const auto current = next++;
				auto &entry = *current;
				// 해제 요청 뒤 접수된 완료를 모두 처리했으면 이 방문의 실행 경계에서 파괴한다.
				bool isDrainedForRetire = false;
				{
					MHLib::utils::CScopedExecutionTimer timer(entry.m_timing);
					if (entry.m_pDelegateWorker == nullptr && entry.m_usesFrame && !worker.m_isStopping)
					{
						const auto now = Clock::now();
						if (entry.m_nextFrameTime <= now)
						{
							// 예정 시각을 한 주기만 전진시키고, 남은 프레임은 다음 순회에서 처리한다.
							entry.m_nextFrameTime += frameInterval;
							workLock.unlock();
							entry.m_upContents->OnUpdate(m_frameInterval);

							// 1. workLock
							workLock.lock();
							didWork = true;
						}
						if (entry.m_nextFrameTime < nextWakeTime)
							nextWakeTime = entry.m_nextFrameTime;
					}

					if (entry.m_pDelegateWorker == nullptr)
					{
						auto &mailbox = *entry.m_upContents->m_spMailbox;
						std::size_t completionCount;
						bool isRetiring;
						{
							// 이번 프레임에 쌓여 있던 완료만 처리하고 새로 들어온 완료는 남겨 둔다.
							std::lock_guard completionLock(mailbox.m_completionLock);
							completionCount = mailbox.m_completionQueue.size();
							// 해제 요청은 같은 락에서 접수를 닫는다. 이때 해제 중이면 completionCount가 남은 완료의 전부다.
							isRetiring = mailbox.m_isRetiring;
						}
						for (std::size_t i = 0; i < completionCount && entry.m_pDelegateWorker == nullptr; ++i)
						{
							std::function<void()> completion;
							{
								// 락을 걸고 완료 콜백 1개를 꺼낸다.
								std::lock_guard completionLock(mailbox.m_completionLock);
								completion.swap(mailbox.m_completionQueue.front());
								mailbox.m_completionQueue.pop_front();
							}
							workLock.unlock();
							// 완료 콜백은 락을 걸지 않고 수행한다.
							completion();
							completion = nullptr;
							workLock.lock();
							didWork = true;
						}
						// Delegate 대상이 있으면 인계 이후 해제된다.
						// 인계 없이 반복이 끝났으면 위에서 센 완료를 모두 처리한 것이고, 해제 중이었다면 큐는 비었다.
						isDrainedForRetire = isRetiring && entry.m_pDelegateWorker == nullptr;
					}
				}

				// 종료 중이면 해제하지 않는다. 남은 완료를 처리한 뒤 Stop이 join 뒤에 정리한다.
				if (isDrainedForRetire && !worker.m_isStopping)
				{
					const ContentsInstanceId instanceId = entry.m_upContents->GetInstanceId();
					std::unique_ptr<IContents> upRetired;
					// 인계 분기와 같은 순서로 락을 다시 잡는다. 이 노드를 옮기거나 지울 수 있는 것은 현재 워커뿐이다.
					workLock.unlock();
					{
						// 1. m_registrationLock
						std::lock_guard registrationLock(m_registrationLock);
						// 2. workLock
						workLock.lock();
						// Stop이 걸려있으면 Stop 쪽에서 해제하게 넘긴다.
						if (m_state == EState::Running)
						{
							m_routes.erase(instanceId);
							upRetired = std::move(entry.m_upContents);
							worker.m_entries.erase(current);
						}
					}

					if (upRetired)
					{
						// 콘텐츠 소멸자는 런타임 락 없이 실행한다. 소멸자가 앱 락이나 런타임 API를 써도 락 순서가 뒤집히지 않는다.
						workLock.unlock();
						upRetired.reset();
						if (auto *pLogger = MHLib::utils::g_pLogger)
						{
							pLogger->WriteLog(MHLib::utils::ELogLevel::Info, L"ContentsRuntime", 0, std::source_location::current(),
								L"event=contents_unregistered instance_id=%llu worker=%zu | 콘텐츠를 해제했습니다.", instanceId, worker.m_index);
						}
						workLock.lock();
					}
					// 락을 놓은 사이에 이미 지나간 다른 엔트리에 완료가 들어왔을 수 있다. 파괴 여부와 상관없이 다시 순회한다.
					didWork = true;
					continue;
				}

				// 넘기기로 결정된 Worker를 다른 스레드로 Entry를 넘긴다.
				if (entry.m_pDelegateWorker != nullptr)
				{
					// 실행 경계에서 락 순서를 맞춘다. 이 노드를 옮길 수 있는 것은 현재 워커뿐이다.
					workLock.unlock();

					// 1. m_registrationLock
					std::lock_guard registrationLock(m_registrationLock);
					// 2. workLock
					workLock.lock();
					SWorker &destination = *entry.m_pDelegateWorker;
					if (m_state == EState::Running)
					{
						// 3. destinationWorkLock
						std::lock_guard destinationWorkLock(destination.m_workLock);
						auto &route = m_routes.find(entry.m_upContents->GetInstanceId())->second;
						auto &mailbox = *entry.m_upContents->m_spMailbox;
						// 4. completionLock
						std::lock_guard completionLock(mailbox.m_completionLock);
						// 노드와 완료 접수 경로를 같이 넘기고, 목적지가 편입할 때까지 추가 인계를 막는다.
						destination.m_delegateQueue.splice(destination.m_delegateQueue.end(), worker.m_entries, current);
						route.m_pWorker = &destination;
						mailbox.m_pWorker = &destination;
						destination.SignalWork();
					}
					else
					{
						entry.m_pDelegateWorker = nullptr;
					}
					// 락을 놓은 사이에 들어온 작업과 취소 후 남은 완료 큐를 다시 확인한다.
					didWork = true;
				}
			}

			if (didWork)
				continue;

			if (worker.m_isStopping)
				break;

			// 신호를 실제로 소비한 뒤에만 새 깨움을 허용하고 다시 순회한다.
			workLock.unlock();
			if (nextWakeTime == Clock::time_point::max())
			{
				worker.m_wakeSignal.acquire();
				worker.m_wakePending = false;
			}
			else if (worker.m_wakeSignal.try_acquire_until(nextWakeTime))
			{
				worker.m_wakePending = false;
			}
			workLock.lock();
		}
	}
}