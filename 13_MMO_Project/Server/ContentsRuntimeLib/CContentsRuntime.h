#pragma once

namespace ContentsRuntimeLib
{
	class CContentsHandle;

	// TakeEntryTimings()가 반환하는 원본 계측값
	struct SEntryTimingSnapshot
	{
		ContentsInstanceId 					m_instanceId;
		std::size_t 						m_workerIndex;
		std::chrono::steady_clock::duration m_totalTime;
		std::size_t 						m_visitCount;
		bool 								m_isDelegating;
		// 인계 요청부터 편입 뒤 첫 수집까지 전환 구간으로 표시한다.
		bool m_didRequestDelegate;
	};

	// 전체 워커 수와 엔트리별 방문 표본을 같은 수집 결과에 담는다.
	struct SEntryTimings
	{
		std::size_t 						m_workerCount;
		std::vector<SEntryTimingSnapshot> 	m_entries;
	};

	class CContentsRuntime final
	{
	public:
		// 자동 인계 스케줄러의 인스턴스 ID. 런타임이 예약하므로 앱은 이 값을 쓰지 않는다.
		static constexpr ContentsInstanceId kDelegateSchedulerInstanceId = (std::numeric_limits<ContentsInstanceId>::max)();

		// 워커 수와 프레임 주기를 지정한다. 시작과 종료는 하나의 제어 스레드가 맡는다.
		// 워커는 1개 이상, 주기는 0보다 커야 한다. 호출자(설정 로더)가 보장한다.
		// delegatePolicy가 None이 아니면 Start()에서 그 정책의 인계 스케줄러를 등록한다.
		CContentsRuntime(std::size_t workerCount, std::chrono::milliseconds frameInterval,
			DelegatePolicies::EDelegatePolicy delegatePolicy = DelegatePolicies::EDelegatePolicy::None);
		~CContentsRuntime();

		// 시작 전이나 실행 중에 등록한다. 워커를 생략하면 등록 수가 가장 적은 곳에 배정한다.
		// 콘텐츠는 비어 있지 않고 인스턴스 ID는 고유해야 하며, 워커를 지정하면 워커 수보다 작아야 한다. 호출자가 보장한다.
		[[nodiscard]]
		bool RegisterContents(std::unique_ptr<IContents> upContents, bool usesFrame,
			std::optional<std::size_t> workerIndex = std::nullopt);
		// 새 완료 접수를 닫는다. 담당 워커가 이미 접수된 완료를 모두 처리한 뒤 실행 경계에서 분리하고 파괴한다.
		// 파괴는 런타임 락을 모두 놓은 뒤 그 워커에서 한다. 앱은 파괴를 따로 마무리하지 않는다.
		[[nodiscard]]
		bool RequestUnregisterContents(ContentsInstanceId instanceId);

		// 등록된 인스턴스의 담당 워커를 시작한다. 인계 정책이 있으면 그 스케줄러를 먼저 등록한다.
		// 이미 시작했거나 종료한 런타임이면 false를 반환하고, 워커 생성 예외는 프로세스를 종료한다.
		[[nodiscard]]
		bool Start() noexcept;

		// 새 요청을 닫고 미확정 인계를 취소한다. 접수된 콜백을 처리한 뒤 워커를 종료한다.
		void Stop();

		// 외부 스레드에서 완료를 접수한다. true는 큐 삽입 성공이며 실행 완료가 아니다.
		// completion은 비어 있지 않아야 하고, Handle은 이 런타임에서 얻은 것이어야 한다. 호출자가 보장한다.
		// 프레임과 완료 콜백에서 빠져나온 예외는 복구하지 않는다.
		[[nodiscard]]
		bool 		PostCompletion(const CContentsHandle &handle, std::function<void()> completion);

		// true는 접수만 뜻한다. 담당 워커가 실행 경계에서 인계하며, Stop이 먼저면 취소한다.
		// 목적지는 워커 수보다 작아야 한다. 호출자가 보장한다.
		[[nodiscard]]
		bool 		RequestDelegate(ContentsInstanceId instanceId, std::size_t destinationWorkerIndex);

		// 등록된 인스턴스의 Handle을 얻는다. 해제 중이거나 없으면 빈 Handle을 반환한다.
		[[nodiscard]]
		CContentsHandle 	GetContentsHandle(ContentsInstanceId instanceId);

		// 엔트리별 완료 방문 누계와 배정을 가져오고 누계를 초기화한다.
		[[nodiscard]]
		SEntryTimings 	TakeEntryTimings();

	private:
		friend struct SCompletionMailbox;
		struct SWorker;
		struct SEntry;
		struct SRoute
		{
			SEntry *m_pEntry;
			SWorker *m_pWorker;
			bool m_isRetiring = false;
		};

		enum class EState
		{
			Registering,
			Running,
			Stopped
		};

		// 워커의 스레드 진입점에서 로그 생산자를 등록한다.
		void workerMain(SWorker &worker);
		// 담당 인스턴스의 프레임과 완료를 순서대로 실행한다.
		void runWorker(SWorker &worker);

	private:
		const std::chrono::milliseconds 				m_frameInterval;
		const DelegatePolicies::EDelegatePolicy 			m_delegatePolicy;
		// 런타임 상태와 배정 경로를 보호하며, 워커의 작업 락보다 먼저 잡는다.
		std::mutex 										m_registrationLock;
		std::unordered_map<ContentsInstanceId, SRoute> 	m_routes;
		EState 											m_state = EState::Registering;
		std::vector<std::unique_ptr<SWorker>> 			m_workers;
	};
}