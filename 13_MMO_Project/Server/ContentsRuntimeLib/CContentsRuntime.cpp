#include "ContentsRuntimeLibPch.h"
#include "IContents.h"
#include "ContentsHandle.h"
#include "CContentsRuntime.h"
#include "MHLib/utils/CScopedExecutionTimer.h"
#include <atomic>
#include <semaphore>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <strsafe.h>
#include <share.h>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <cwchar>
#include <filesystem>
#include <fstream>
#include <limits>
#include <new>
#include <source_location>
#include <stdexcept>
#include <string>
#include <type_traits>
#include "MHLib/utils/CSingleton.h"
#include "MHLib/utils/CLockGuard.h"
#pragma warning(push)
// 생산자 큐의 의도된 캐시 라인 정렬 패딩만 격리한다.
#pragma warning(disable: 4324)
#include "MHLib/containers/CLFSpscQueue.h"
#include "MHLib/utils/CLogger.h"
#pragma warning(pop)

namespace ContentsRuntimeLib
{
	// 엔트리가 끝낸 방문의 시간과 횟수를 함께 보관한다.
	struct SEntryTiming final : MHLib::utils::IExecutionTimeSink
	{
		// workLock 아래에서 방문 시간과 방문 한 건을 기록한다.
		void Record(std::chrono::steady_clock::duration elapsed) noexcept override
		{
			totalTime += elapsed;
			++visitCount;
		}

		std::chrono::steady_clock::duration totalTime{};
		std::size_t visitCount = 0;
	};

	struct CContentsRuntime::SEntry
	{
		std::unique_ptr<IContents> 				upContents;
		bool 									usesFrame;
		std::chrono::steady_clock::time_point 	nextFrameTime;
		SWorker 								*pDelegateWorker = nullptr;

		SEntryTiming 							timing;
		bool 									didRequestDelegate = false;
	};

	struct CContentsRuntime::SWorker
	{
		// 실행 목록·인계 큐, 인계 요청과 워커 종료 상태, 엔트리 방문 누계를 보호한다.
		std::mutex 			workLock;
		std::list<SEntry> 	entries;
		std::list<SEntry> 	delegateQueue;
		std::thread 		thread;
		bool 				isStopping = false;

		std::binary_semaphore 	wakeSignal{0};
		std::atomic<bool> 		wakePending = false;

		// 대기 전에도 신호를 남기고, 아직 소비하지 않은 신호와 합친다.
		void SignalWork() noexcept
		{
			if (!wakePending.exchange(true))
				wakeSignal.release();
		}
	};

	struct SCompletionMailbox
	{
		explicit SCompletionMailbox(const CContentsRuntime &runtime)
			: pRuntime(&runtime)
		{
		}

		// 담당 워커가 없거나 해제 중이면 새 완료를 받지 않는다.
		std::mutex 							completionLock;
		std::deque<std::function<void()>> 	completionQueue;
		const CContentsRuntime *const 		pRuntime;
		CContentsRuntime::SWorker 			*pWorker = nullptr;
		bool 								isRetiring = false;
	};

	CContentsRuntime::CContentsRuntime(std::size_t workerCount, std::chrono::milliseconds frameInterval)
		: m_frameInterval(frameInterval)
		, m_upRetiredEntries(std::make_unique<SWorker>())
	{
		m_workers.reserve(workerCount);
		for (std::size_t i = 0; i < workerCount; ++i)
			m_workers.push_back(std::make_unique<SWorker>());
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
		SWorker *pWorker = m_workers[workerIndex.value_or(0)].get();
		if (!workerIndex)
		{
			std::size_t minEntryCount = std::numeric_limits<std::size_t>::max();
			for (const auto &upWorker : m_workers)
			{
				// 2. workLock - 워커별로 잡았다 놓는다.
				std::lock_guard workLock(upWorker->workLock);
				const auto entryCount = upWorker->entries.size() + upWorker->delegateQueue.size();
				if (entryCount < minEntryCount)
				{
					pWorker = upWorker.get();
					minEntryCount = entryCount;
				}
			}
		}

		const bool isRunning = m_state == EState::Running;
		using Clock = std::chrono::steady_clock;
		const auto now = Clock::now();
		if (isRunning && m_frameInterval >= std::chrono::duration_cast<std::chrono::milliseconds>(Clock::time_point::max() - now))
			return false;

		// #3 : 노드와 경로 등록에 필요한 할당을 마친 뒤 실행 목록에 게시한다.
		std::list<SEntry> pending;
		auto &entry = pending.emplace_back();
		// 2. workLock
		std::lock_guard workLock(pWorker->workLock);
		m_routes.emplace(instanceId, SRoute{&entry, pWorker});
		entry.upContents = std::move(upContents);
		entry.usesFrame = usesFrame;

		if (isRunning)
		{
			entry.nextFrameTime = now + m_frameInterval;
			auto &mailbox = *entry.upContents->m_spMailbox;
			// 3. completionLock
			std::lock_guard completionLock(mailbox.completionLock);
			mailbox.pWorker = pWorker;
		}
		pWorker->entries.splice(pWorker->entries.end(), pending);
		if (isRunning)
			pWorker->SignalWork();

		return true;
	}

	bool CContentsRuntime::RequestUnregisterContents(ContentsInstanceId instanceId)
	{
		// 1. registrationLock
		std::lock_guard registrationLock(m_registrationLock);
		const auto route = m_routes.find(instanceId);
		if (m_state != EState::Running || route == m_routes.end() || route->second.isRetiring)
			return false;

		auto &mailbox = *route->second.pEntry->upContents->m_spMailbox;
		// 2. completionLock
		std::lock_guard completionLock(mailbox.completionLock);
		// 큐의 맨 뒤에 콜백을 넣는다.
		// - 이미 큐에 들어간 작업을 처리하기 위함
		mailbox.completionQueue.emplace_back([this, instanceId]()
			{
				// 워커가 작업 락을 놓고 실행하는 완료 콜백이므로 등록 락부터 잡는다.
				// 1. registrationLock
				std::lock_guard registrationLock(m_registrationLock);
				if (m_state != EState::Running)
					return;

				const auto &route = m_routes.find(instanceId)->second;
				// 2. workLock
				std::lock_guard workLock(route.pWorker->workLock);
				// 회수용 워커를 지정한다.
				route.pEntry->pDelegateWorker = m_upRetiredEntries.get();
			});

		route->second.isRetiring = true;
		mailbox.isRetiring = true;
		mailbox.pWorker->SignalWork();
		return true;
	}

	bool CContentsRuntime::TryFinishUnregister(ContentsInstanceId instanceId)
	{
		std::unique_ptr<IContents> upRetired;
		{
			// 1. registrationLock
			std::lock_guard registrationLock(m_registrationLock);
			const auto route = m_routes.find(instanceId);
			if (m_state != EState::Running || route == m_routes.end() || route->second.pWorker != m_upRetiredEntries.get())
				return false;

			// 인계와 같은 등록 락에서 대기 목록을 읽는다. 이 목록을 순회하는 워커는 없다.
			auto &retired = m_upRetiredEntries->delegateQueue;
			for (auto entry = retired.begin(); entry != retired.end(); ++entry)
			{
				if (&*entry == route->second.pEntry)
				{
					upRetired = std::move(entry->upContents);
					retired.erase(entry);
					m_routes.erase(route);
					break;
				}
			}
		}
		return upRetired != nullptr;
	}

	bool CContentsRuntime::Start() noexcept
	{
		// 1. registrationLock
		std::lock_guard registrationLock(m_registrationLock);
		using Clock = std::chrono::steady_clock;
		const auto now = Clock::now();
		if (m_state != EState::Registering || m_workers.empty() || m_frameInterval.count() <= 0
			|| m_frameInterval >= std::chrono::duration_cast<std::chrono::milliseconds>(Clock::time_point::max() - now))
			return false;

		for (const auto &upWorker : m_workers)
		{
			for (auto &entry : upWorker->entries)
			{
				entry.nextFrameTime = now + m_frameInterval;
				auto &mailbox = *entry.upContents->m_spMailbox;
				// 2. completionLock
				std::lock_guard completionLock(mailbox.completionLock);
				mailbox.pWorker = upWorker.get();
			}
		}

		for (const auto &upWorker : m_workers)
			upWorker->thread = std::thread(&CContentsRuntime::workerMain, this, std::ref(*upWorker));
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
				auto &mailbox = *route.pEntry->upContents->m_spMailbox;
				std::lock_guard completionLock(mailbox.completionLock);
				mailbox.pWorker = nullptr;
			}
			for (const auto &upWorker : m_workers)
			{
				{
					std::lock_guard workLock(upWorker->workLock);
					upWorker->isStopping = true;
				}

				upWorker->SignalWork();
			}
		}

		for (const auto &upWorker : m_workers)
			upWorker->thread.join();

		// 마지막 틱을 전제로 하지 않는다. 아직 마무리되지 않은 해제를 join 뒤 정리한다.
		std::list<SEntry> retired;
		{
			// 1. m_registrationLock
			std::lock_guard registrationLock(m_registrationLock);
			retired.splice(retired.end(), m_upRetiredEntries->delegateQueue);
			for (const auto &upWorker : m_workers)
			{
				for (auto next = upWorker->entries.begin(); next != upWorker->entries.end();)
				{
					const auto entry = next++;
					if (m_routes.find(entry->upContents->GetInstanceId())->second.isRetiring)
						retired.splice(retired.end(), upWorker->entries, entry);
				}
			}

			for (const auto &entry : retired)
				m_routes.erase(entry.upContents->GetInstanceId());
		}
	}

	ContentsHandle CContentsRuntime::GetContentsHandle(ContentsInstanceId instanceId)
	{
		ContentsHandle handle;
		std::lock_guard registrationLock(m_registrationLock);
		if (m_state != EState::Stopped)
		{
			const auto route = m_routes.find(instanceId);
			if (route != m_routes.end() && !route->second.isRetiring)
				handle = route->second.pEntry->upContents->GetContentsHandle();
		}
		return handle;
	}

	bool CContentsRuntime::PostCompletion(const ContentsHandle &handle, std::function<void()> completion)
	{
		if (!completion)
			return false;

		auto spMailbox = handle.m_wpMailbox.lock();
		if (!spMailbox)
			return false;

		// 1. completionLock
		std::lock_guard completionLock(spMailbox->completionLock);
		if (spMailbox->pWorker == nullptr || spMailbox->isRetiring || spMailbox->pRuntime != this)
			return false;

		spMailbox->completionQueue.emplace_back(std::move(completion));
		// 닫기나 인계가 담당 워커를 바꾸기 전에 신호를 남긴다.
		spMailbox->pWorker->SignalWork();
		return true;
	}

	bool CContentsRuntime::RequestDelegate(ContentsInstanceId instanceId, std::size_t destinationWorkerIndex)
	{
		// 1. m_registrationLock
		std::lock_guard registrationLock(m_registrationLock);
		if (m_state != EState::Running || destinationWorkerIndex >= m_workers.size())
			return false;

		const auto route = m_routes.find(instanceId);
		if (route == m_routes.end() || route->second.isRetiring)
			return false;

		const SRoute &target = route->second;
		SWorker *pDestination = m_workers[destinationWorkerIndex].get();
		if (target.pWorker == pDestination)
			return false;
		{
			// 2. workLock
			std::lock_guard workLock(target.pWorker->workLock);
			if (target.pEntry->pDelegateWorker != nullptr)
				return false;
			target.pEntry->pDelegateWorker = pDestination;
			target.pEntry->didRequestDelegate = true;
		}
		target.pWorker->SignalWork();
		return true;
	}

	SEntryTimings CContentsRuntime::TakeEntryTimings()
	{
		std::lock_guard registrationLock(m_registrationLock);
		SEntryTimings timings{m_workers.size(), {}};
		timings.entries.reserve(m_routes.size());
		for (std::size_t i = 0; i < m_workers.size(); ++i)
		{
			auto &worker = *m_workers[i];
			std::lock_guard workLock(worker.workLock);
			for (auto &entry : worker.entries)
			{
				const bool isDelegating = entry.pDelegateWorker != nullptr;
				// 편입이 끝난 뒤의 첫 표본까지 배정 전환으로 표시한다.
				const bool didRequestDelegate = isDelegating || std::exchange(entry.didRequestDelegate, false);
				timings.entries.push_back({entry.upContents->GetInstanceId(), i, std::exchange(entry.timing.totalTime, {}),
					std::exchange(entry.timing.visitCount, 0), isDelegating, didRequestDelegate});
			}

			// 편입 대기 중인 엔트리도 인계 중으로 표시해 목적지를 빈 워커로 오인하지 않게 한다.
			for (auto &entry : worker.delegateQueue)
			{
				timings.entries.push_back({entry.upContents->GetInstanceId(), i, std::exchange(entry.timing.totalTime, {}),
					std::exchange(entry.timing.visitCount, 0), true, entry.didRequestDelegate});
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
	void CContentsRuntime::runWorker(SWorker &worker)
	{
		using Clock = std::chrono::steady_clock;
		const auto frameInterval = std::chrono::duration_cast<Clock::duration>(m_frameInterval);
		// 1. workLock
		std::unique_lock workLock(worker.workLock);
		while (true)
		{
			// workLock이 걸린 상태에서 자신에게 온 Entry를 받는다.
			for (auto &entry : worker.delegateQueue)
				entry.pDelegateWorker = nullptr;

			worker.entries.splice(worker.entries.end(), worker.delegateQueue);

			bool didWork = false;
			auto nextWakeTime = Clock::time_point::max();
			for (auto next = worker.entries.begin(); next != worker.entries.end();)
			{
				const auto current = next++;
				auto &entry = *current;
				{
					MHLib::utils::CScopedExecutionTimer timer(entry.timing);
					if (entry.pDelegateWorker == nullptr && entry.usesFrame && !worker.isStopping)
					{
						const auto now = Clock::now();
						if (entry.nextFrameTime <= now)
						{
							// 예정 시각을 한 주기만 전진시키고, 남은 프레임은 다음 순회에서 처리한다.
							entry.nextFrameTime += frameInterval;
							workLock.unlock();
							entry.upContents->OnUpdate();

							// 1. workLock
							workLock.lock();
							didWork = true;
						}
						if (entry.nextFrameTime < nextWakeTime)
							nextWakeTime = entry.nextFrameTime;
					}

					if (entry.pDelegateWorker == nullptr)
					{
						auto &mailbox = *entry.upContents->m_spMailbox;
						std::size_t completionCount;
						{
							// 이번 프레임에 쌓여 있던 완료만 처리하고 새로 들어온 완료는 남겨 둔다.
							std::lock_guard completionLock(mailbox.completionLock);
							completionCount = mailbox.completionQueue.size();
						}
						for (std::size_t i = 0; i < completionCount && entry.pDelegateWorker == nullptr; ++i)
						{
							std::function<void()> completion;
							{
								// 락을 걸고 완료 콜백 1개를 꺼낸다.
								std::lock_guard completionLock(mailbox.completionLock);
								completion.swap(mailbox.completionQueue.front());
								mailbox.completionQueue.pop_front();
							}
							workLock.unlock();
							// 완료 콜백은 락을 걸지 않고 수행한다.
							completion();
							completion = nullptr;
							workLock.lock();
							didWork = true;
						}
					}
				}

				// 넘기기로 결정된 Worker를 다른 스레드로 Entry를 넘긴다.
				if (entry.pDelegateWorker != nullptr)
				{
					// 실행 경계에서 락 순서를 맞춘다. 이 노드를 옮길 수 있는 것은 현재 워커뿐이다.
					workLock.unlock();

					// 1. m_registrationLock
					std::lock_guard registrationLock(m_registrationLock);
					// 2. workLock
					workLock.lock();
					SWorker &destination = *entry.pDelegateWorker;
					if (m_state == EState::Running)
					{
						// 3. destinationWorkLock
						std::lock_guard destinationWorkLock(destination.workLock);
						auto &route = m_routes.find(entry.upContents->GetInstanceId())->second;
						auto &mailbox = *entry.upContents->m_spMailbox;
						// 4. completionLock
						std::lock_guard completionLock(mailbox.completionLock);
						// 노드와 완료 접수 경로를 같이 넘기고, 목적지가 편입할 때까지 추가 인계를 막는다.
						destination.delegateQueue.splice(destination.delegateQueue.end(), worker.entries, current);
						route.pWorker = &destination;
						mailbox.pWorker = &destination;
						destination.SignalWork();
					}
					else
					{
						entry.pDelegateWorker = nullptr;
					}
					// 락을 놓은 사이에 들어온 작업과 취소 후 남은 완료 큐를 다시 확인한다.
					didWork = true;
				}
			}

			if (didWork)
				continue;

			if (worker.isStopping)
				break;

			// 신호를 실제로 소비한 뒤에만 새 깨움을 허용하고 다시 순회한다.
			workLock.unlock();
			if (nextWakeTime == Clock::time_point::max())
			{
				worker.wakeSignal.acquire();
				worker.wakePending = false;
			}
			else if (worker.wakeSignal.try_acquire_until(nextWakeTime))
			{
				worker.wakePending = false;
			}
			workLock.lock();
		}
	}
}