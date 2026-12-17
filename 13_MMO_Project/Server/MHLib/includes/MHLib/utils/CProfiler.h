#pragma once

namespace MHLib::utils
{
	class CProfiler;
	inline CProfiler *g_pProfiler = nullptr;

	// 한 스레드의 측정 자리 하나에 대한 누적값. 그 스레드만 쓰므로 lock 없이 load/store로 갱신한다.
	// 출력 스레드가 동시에 읽기 때문에(일반 변수면 C++ 표준상 데이터 경합) atomic으로 둔다. 기록 쪽은 relaxed load/store만
	// 쓰므로 x64 MSVC에서 일반 mov로 컴파일되어 일반 변수와 비용이 같다(lock 접두사·메모리 배리어 없음).
	// Record를 /O2로 컴파일한 어셈블리(/FAs)로 확인했다: 칸마다 mov 읽기 → inc/add → mov 쓰기뿐이다.
	// RMW는 출력 스레드가 최댓값을 되돌리는 exchange 하나뿐이다. 읽는 도중의 기록으로 생기는 작은 어긋남은 허용한다.
	struct SProfile
	{
		// 구간 상한(µs). 마지막 칸은 상한을 넘은 건수다.
		inline static constexpr std::array<UINT64, 13> kBucketUpperMicroseconds{
			10, 25, 50, 100, 250, 500, 1000, 2500, 5000, 10000, 25000, 50000, 100000};
		inline static constexpr size_t kBucketCount = kBucketUpperMicroseconds.size() + 1;
		inline static constexpr UINT64 kNanosecondsPerMicrosecond = 1000;

		std::array<std::atomic<UINT64>, kBucketCount> 	m_buckets{};				// 구간별 누적 건수
		std::atomic<UINT64> 							m_totalNanoseconds = 0;		// 누적 경과 시간
		std::atomic<UINT64> 							m_maxNanoseconds = 0;		// 지난 출력 이후 최댓값

		void Record(UINT64 elapsedNanoseconds) noexcept
		{
			const UINT64 elapsedMicroseconds = elapsedNanoseconds / kNanosecondsPerMicrosecond;
			size_t index = 0;
			while (index < kBucketUpperMicroseconds.size() && elapsedMicroseconds > kBucketUpperMicroseconds[index])
			{
				++index;
			}
			addOwned(m_buckets[index], 1);
			addOwned(m_totalNanoseconds, elapsedNanoseconds);
			if (elapsedNanoseconds > m_maxNanoseconds.load(std::memory_order_relaxed))
			{
				m_maxNanoseconds.store(elapsedNanoseconds, std::memory_order_relaxed);
			}
		}

	private:
		static void addOwned(std::atomic<UINT64> &value, UINT64 amount) noexcept
		{
			value.store(value.load(std::memory_order_relaxed) + amount, std::memory_order_relaxed);
		}
	};

	// 측정 자리 수의 상한. 측정 자리 번호는 프로세스 전체에서 한 번 정해지고 돌려주지 않는다.
	inline constexpr UINT32 kMaxProfileCount = 128;

	// 스레드마다 하나. 스레드가 처음 기록할 때 CProfiler가 만든다.
	struct STlsProfileInfo
	{
		DWORD 									m_threadId = GetCurrentThreadId();
		std::array<SProfile, kMaxProfileCount> 	m_profiles{};		// 측정 자리 번호로 찾는다

		// 출력 스레드만 쓴다: 지난번 출력 때의 누적값
		std::array<std::array<UINT64, SProfile::kBucketCount>, kMaxProfileCount> 	m_reportedBuckets{};
		std::array<UINT64, kMaxProfileCount> 									m_reportedTotalNanoseconds{};
	};

	// 측정 자리. 직접 쓰지 않고 PROFILE_SCOPE·PROFILE_RECORD 매크로가 함수 안 정적 객체로 만든다.
	// 처음 지날 때 한 번 번호를 받고, 모든 스레드가 같은 번호의 칸에 기록한다. 이름은 문자열 상수여야 한다.
	class CProfilePoint final : public IExecutionTimeSink
	{
	public:
		explicit CProfilePoint(const char *pName) noexcept
			: m_index(sm_pointCount.fetch_add(1, std::memory_order_relaxed))
		{
			// 측정 자리가 상한을 넘으면 Release에서도 멈춘다(칸 배열 밖에 쓰지 않게).
			if (m_index >= kMaxProfileCount)
			{
				__debugbreak();
			}
			sm_pNames[m_index].store(pName, std::memory_order_release);
		}

		CProfilePoint(const CProfilePoint &) = delete;
		CProfilePoint &operator=(const CProfilePoint &) = delete;

		// g_pProfiler가 없으면(측정하지 않는 서버) 아무것도 하지 않는다.
		void Record(std::chrono::steady_clock::duration elapsed) noexcept override;

	private:
		friend class CProfiler;

		const UINT32 m_index;

		inline static std::atomic<UINT32> 										sm_pointCount = 0;
		inline static std::array<std::atomic<const char *>, kMaxProfileCount> 	sm_pNames{};
	};

	// 측정 자리별·스레드별 누적값을 모아 주기마다 CSV로 출력한다. 파일마다 그 주기의 값만 담는다.
	// 자기 스레드를 두지 않는다. 로거의 주기 콜백(CLogger::SetPeriodicCallback)에서 Poll을 불러 로거 스레드가 출력한다.
	// Poll과 Stop은 동시에 부르지 않는다. Stop 전에 주기 콜백을 해제한다(해제는 진행 중인 호출까지 기다린다).
	class CProfiler final
	{
	public:
		inline static constexpr UINT32 kMaxThreadCount = 64;	// 기록하는 스레드 수의 상한

		CProfiler() = default;
		CProfiler(const CProfiler &) = delete;
		CProfiler &operator=(const CProfiler &) = delete;

		~CProfiler()
		{
			for (auto &pInfo : m_pProfileInfos)
			{
				delete pInfo.load(std::memory_order_acquire);
			}
		}

		// interval이 0이면 Poll은 아무것도 하지 않고 Stop 때 한 번만 쓴다.
		[[nodiscard]]
		bool Start(const std::filesystem::path &directory, std::chrono::seconds interval)
		{
			std::error_code error;
			std::filesystem::create_directories(directory, error);
			if (error)
			{
				return false;
			}
			m_directory = directory;
			SYSTEMTIME now{};
			GetLocalTime(&now);
			char startTime[32]{};
			std::snprintf(startTime, sizeof(startTime), "%04u%02u%02u_%02u%02u%02u", now.wYear, now.wMonth, now.wDay,
				now.wHour, now.wMinute, now.wSecond);
			m_startTime = startTime;
			m_interval = interval;
			m_nextOutputTime = std::chrono::steady_clock::now() + interval;
			m_isStarted = true;
			return true;
		}

		// 출력 주기가 지났으면 이번 주기 값을 쓴다. 로거 주기 콜백처럼 짧은 간격으로 반복해서 부른다.
		void Poll() noexcept
		{
			if (!m_isStarted || m_interval.count() == 0)
			{
				return;
			}
			const auto now = std::chrono::steady_clock::now();
			if (now < m_nextOutputTime)
			{
				return;
			}
			m_nextOutputTime = now + m_interval;
			(void)writeCsv();
		}

		// 마지막 주기의 값을 한 번 쓴다. 여러 번 불러도 한 번만 동작한다.
		void Stop() noexcept
		{
			if (!m_isStarted)
			{
				return;
			}
			(void)writeCsv();
			m_isStarted = false;
		}

	private:
		friend class CProfilePoint;

		// 한 출력 주기의 값
		struct SInterval
		{
			std::array<UINT64, SProfile::kBucketCount> 	m_buckets{};
			UINT64 										m_count = 0;
			UINT64 										m_totalNanoseconds = 0;
			UINT64 										m_maxNanoseconds = 0;

			void Add(const SInterval &interval) noexcept
			{
				for (size_t index = 0; index < SProfile::kBucketCount; ++index)
				{
					m_buckets[index] += interval.m_buckets[index];
				}
				m_count += interval.m_count;
				m_totalNanoseconds += interval.m_totalNanoseconds;
				m_maxNanoseconds = (std::max)(m_maxNanoseconds, interval.m_maxNanoseconds);
			}
		};

		// 이 스레드의 정보. 처음 부르면 만들어 등록한다(원래 AllocThreadInfo).
		// 프로파일러가 바뀌면(시험에서 다시 만들 때) 새로 받는다.
		[[nodiscard]]
		STlsProfileInfo &getThreadInfo() noexcept
		{
			struct SThreadSlot
			{
				CProfiler 		*m_pOwner = nullptr;
				STlsProfileInfo *m_pInfo = nullptr;
			};
			thread_local SThreadSlot slot;
			if (slot.m_pOwner != this)
			{
				const UINT32 index = m_infoCount.fetch_add(1, std::memory_order_relaxed);
				// 기록하는 스레드가 상한을 넘으면 Release에서도 멈춘다(정보 배열 밖에 쓰지 않게).
				if (index >= kMaxThreadCount)
				{
					__debugbreak();
				}
				slot.m_pInfo = new STlsProfileInfo;
				slot.m_pOwner = this;
				m_pProfileInfos[index].store(slot.m_pInfo, std::memory_order_release);
			}
			return *slot.m_pInfo;
		}

		// 이번 주기에 기록이 있는 측정 자리마다 스레드 합계 행(all)과 기록한 스레드의 행을 쓴다.
		[[nodiscard]]
		bool writeCsv() noexcept
		{
			char fileName[64]{};
			std::snprintf(fileName, sizeof(fileName), "Profile_%s_%04u.csv", m_startTime.c_str(), m_fileSequence++);
			std::ofstream file(m_directory / fileName, std::ios::binary);
			if (!file)
			{
				return false;
			}
			file << "thread_id,section,count,total_us,mean_us,p50_us,p95_us,p99_us,max_us";
			for (const UINT64 upperMicroseconds : SProfile::kBucketUpperMicroseconds)
			{
				file << ",le_" << upperMicroseconds << "us";
			}
			file << ",over_" << SProfile::kBucketUpperMicroseconds.back() << "us\n";

			const UINT32 pointCount = (std::min)(CProfilePoint::sm_pointCount.load(std::memory_order_acquire), kMaxProfileCount);
			const UINT32 infoCount = (std::min)(m_infoCount.load(std::memory_order_acquire), kMaxThreadCount);
			for (UINT32 pointIndex = 0; pointIndex < pointCount; ++pointIndex)
			{
				const char *pName = CProfilePoint::sm_pNames[pointIndex].load(std::memory_order_acquire);
				if (pName == nullptr)
				{
					continue;
				}
				SInterval total{};
				std::vector<std::pair<DWORD, SInterval>> threadIntervals;
				for (UINT32 infoIndex = 0; infoIndex < infoCount; ++infoIndex)
				{
					STlsProfileInfo *pInfo = m_pProfileInfos[infoIndex].load(std::memory_order_acquire);
					if (pInfo == nullptr)
					{
						continue;
					}
					const SInterval interval = takeInterval(*pInfo, pointIndex);
					if (interval.m_count == 0)
					{
						continue;
					}
					total.Add(interval);
					threadIntervals.emplace_back(pInfo->m_threadId, interval);
				}
				// 이번 주기에 기록이 없는 측정 자리는 행을 쓰지 않는다.
				if (total.m_count == 0)
				{
					continue;
				}
				writeRow(file, "all", pName, total);
				for (const auto &[threadId, interval] : threadIntervals)
				{
					writeRow(file, std::to_string(threadId).c_str(), pName, interval);
				}
			}
			return static_cast<bool>(file);
		}

		// 누적값을 락 없이 읽어 지난번 출력값과의 차이를 낸다. 최댓값은 읽으며 0으로 되돌린다.
		[[nodiscard]]
		static SInterval takeInterval(STlsProfileInfo &info, UINT32 pointIndex) noexcept
		{
			SProfile &profile = info.m_profiles[pointIndex];
			auto &reportedBuckets = info.m_reportedBuckets[pointIndex];
			SInterval interval{};
			for (size_t index = 0; index < SProfile::kBucketCount; ++index)
			{
				const UINT64 cumulative = profile.m_buckets[index].load(std::memory_order_relaxed);
				interval.m_buckets[index] = cumulative - reportedBuckets[index];
				interval.m_count += interval.m_buckets[index];
				reportedBuckets[index] = cumulative;
			}
			const UINT64 cumulativeTotal = profile.m_totalNanoseconds.load(std::memory_order_relaxed);
			interval.m_totalNanoseconds = cumulativeTotal - info.m_reportedTotalNanoseconds[pointIndex];
			info.m_reportedTotalNanoseconds[pointIndex] = cumulativeTotal;
			interval.m_maxNanoseconds = profile.m_maxNanoseconds.exchange(0, std::memory_order_relaxed);
			return interval;
		}

		// interval.m_count는 0이 아니어야 한다.
		static void writeRow(std::ofstream &file, const char *pThread, const char *pName, const SInterval &interval) noexcept
		{
			const double maxMicroseconds = static_cast<double>(interval.m_maxNanoseconds) / SProfile::kNanosecondsPerMicrosecond;
			const double totalMicroseconds = static_cast<double>(interval.m_totalNanoseconds) / SProfile::kNanosecondsPerMicrosecond;
			char line[256]{};
			std::snprintf(line, sizeof(line), "%s,%s,%llu,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f", pThread, pName, interval.m_count,
				totalMicroseconds, totalMicroseconds / interval.m_count, getPercentile(interval, 50, maxMicroseconds),
				getPercentile(interval, 95, maxMicroseconds), getPercentile(interval, 99, maxMicroseconds), maxMicroseconds);
			file << line;
			for (const UINT64 bucketCount : interval.m_buckets)
			{
				file << ',' << bucketCount;
			}
			file << '\n';
		}

		// 백분위는 그 순위가 속한 구간의 상한으로 보고한다. 실측 최댓값을 넘지 않게 자른다.
		[[nodiscard]]
		static double getPercentile(const SInterval &interval, UINT64 percentile, double maxMicroseconds) noexcept
		{
			const UINT64 rank = (interval.m_count * percentile + 99) / 100;
			UINT64 accumulated = 0;
			const size_t upperCount = SProfile::kBucketUpperMicroseconds.size();
			for (size_t index = 0; index < upperCount; ++index)
			{
				accumulated += interval.m_buckets[index];
				if (accumulated >= rank)
				{
					return (std::min)(static_cast<double>(SProfile::kBucketUpperMicroseconds[index]), maxMicroseconds);
				}
			}
			return maxMicroseconds;
		}

	private:
		std::array<std::atomic<STlsProfileInfo *>, kMaxThreadCount> 	m_pProfileInfos{};	// 스레드별 정보
		std::atomic<UINT32> 											m_infoCount = 0;
		std::filesystem::path 											m_directory;
		std::string 													m_startTime;
		UINT32 															m_fileSequence = 0;
		std::chrono::seconds 											m_interval{};
		std::chrono::steady_clock::time_point 							m_nextOutputTime{};
		bool 															m_isStarted = false;
	};

	inline void CProfilePoint::Record(std::chrono::steady_clock::duration elapsed) noexcept
	{
		CProfiler *pProfiler = g_pProfiler;
		if (pProfiler == nullptr)
		{
			return;
		}
		const auto elapsedNanoseconds = static_cast<UINT64>(
			(std::max)(std::chrono::duration_cast<std::chrono::nanoseconds>(elapsed).count(), 0LL));
		pProfiler->getThreadInfo().m_profiles[m_index].Record(elapsedNanoseconds);
	}

	// enum 값마다 측정 자리 하나를 두는 표. 같은 코드 위치에서 enum 값(패킷 종류, DB 요청 종류 등)별로 나눠 잴 때 쓴다.
	// 직접 쓰지 않고 PROFILE_INIT·PROFILE_SCOPE_ENUM 매크로로 쓴다. 이름은 nameOf(값)이 돌려주는 정적 수명 문자열이고,
	// nullptr을 돌려주는 값은 측정 자리를 만들지 않는다.
	template<typename TEnum, size_t Count>
	class CProfilePointTable final
	{
	public:
		template<typename TNameOf>
		explicit CProfilePointTable(TNameOf nameOf) noexcept
		{
			for (size_t index = 0; index < Count; ++index)
			{
				if (const char *pName = nameOf(static_cast<TEnum>(index)))
				{
					m_points[index].emplace(pName);
				}
			}
		}

		CProfilePointTable(const CProfilePointTable &) = delete;
		CProfilePointTable &operator=(const CProfilePointTable &) = delete;

		// 측정 자리가 없는 값은 호출자 버그로 보고 멈춘다.
		[[nodiscard]]
		CProfilePoint &At(TEnum value) noexcept
		{
			const auto index = static_cast<size_t>(value);
			if (index >= Count || !m_points[index].has_value())
			{
				__debugbreak();
			}
			return *m_points[index];
		}

	private:
		std::array<std::optional<CProfilePoint>, Count> m_points;
	};
}

// 현재 블록이 끝날 때까지의 시간을 name 측정 자리에 기록한다. 측정 자리(정적 CProfilePoint)와 RAII 측정기를 만든다.
// 두 번째 인자로 duration 변수를 넘기면 경과 시간을 거기에도 쓴다(블록이 끝난 뒤에 읽는다).
//   {
//       PROFILE_SCOPE("Net.WSASend");
//       retVal = WSASend(...);
//   }
//   std::chrono::steady_clock::duration elapsed{};
//   {
//       PROFILE_SCOPE("Map.Update", elapsed);
//       ...
//   }
// 변수 이름은 줄 번호로 구분하므로 한 블록에 여러 개를 둘 수 있다(한 줄에는 하나).
// 측정 자리는 처음 지날 때의 name으로 한 번 정해진다. name은 문자열 리터럴이어야 한다.
#define MHLIB_PROFILE_CONCAT_INNER(a, b) a##b
#define MHLIB_PROFILE_CONCAT(a, b) MHLIB_PROFILE_CONCAT_INNER(a, b)
#define PROFILE_SCOPE(name, ...)                                                                                  \
	static MHLib::utils::CProfilePoint MHLIB_PROFILE_CONCAT(s_profilePoint, __LINE__)(name);                      \
	MHLib::utils::CScopedExecutionTimer MHLIB_PROFILE_CONCAT(profileTimer, __LINE__)(                             \
		MHLIB_PROFILE_CONCAT(s_profilePoint, __LINE__), ##__VA_ARGS__)

// 블록 실행 시간이 아니라 따로 구한 시간(예정 시각 대비 지연 등)을 측정 자리 name에 기록한다.
//   PROFILE_RECORD("Contents.FrameDelay", now - scheduledTime);
// 측정 자리는 PROFILE_SCOPE와 같이 처음 지날 때의 name으로 한 번 정해진다.
#define PROFILE_RECORD(name, elapsed)                                                                             \
	do                                                                                                            \
	{                                                                                                             \
		static MHLib::utils::CProfilePoint s_profilePoint(name);                                                  \
		s_profilePoint.Record(elapsed);                                                                            \
	} while (false)

// enum 값별 측정 자리 표(정적 CProfilePointTable)를 만든다. count는 표 크기(enum 최댓값 + 1),
// nameOf는 enum 값을 정적 수명 문자열로 바꾸는 함수다(생성기의 ToString 등). 이름이 nullptr인 값은 측정하지 않는다.
//   PROFILE_INIT(s_packetPoints, EPacketType, kMaxPacketType + 1, ToString);
#define PROFILE_INIT(table, TEnum, count, nameOf) static MHLib::utils::CProfilePointTable<TEnum, count> table(nameOf)

// 현재 블록이 끝날 때까지의 시간을 표에서 value에 해당하는 측정 자리에 기록한다. 두 번째 이후 인자는 PROFILE_SCOPE와 같다.
//   PROFILE_SCOPE_ENUM(s_packetPoints, static_cast<EPacketType>(opcode), elapsed);
#define PROFILE_SCOPE_ENUM(table, value, ...)                                                                     \
	MHLib::utils::CScopedExecutionTimer MHLIB_PROFILE_CONCAT(profileTimer, __LINE__)((table).At(value), ##__VA_ARGS__)
