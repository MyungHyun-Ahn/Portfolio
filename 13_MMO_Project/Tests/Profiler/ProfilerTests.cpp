// 포팅 코드(MHLib) 헤더의 W4 경고는 GameServer PCH와 같은 방식으로 이 구간에서만 끈다.
#pragma warning(push)
#pragma warning(disable: 4100 4324)
#include "MHLib/MHLibPch.h"
#pragma warning(pop)

using MHLib::utils::CProfilePoint;
using MHLib::utils::CProfiler;
using namespace std::chrono_literals;

namespace
{
	int g_failureCount = 0;

	void Check(bool isPassed, const char *pMessage)
	{
		if (!isPassed)
		{
			std::printf("FAIL: %s\n", pMessage);
			++g_failureCount;
		}
	}

	std::vector<std::string> ReadLines(const std::filesystem::path &path)
	{
		std::ifstream file(path);
		std::vector<std::string> lines;
		for (std::string line; std::getline(file, line);)
		{
			lines.push_back(line);
		}
		return lines;
	}

	std::vector<std::filesystem::path> ListCsv(const std::filesystem::path &directory)
	{
		std::vector<std::filesystem::path> files;
		for (const auto &entry : std::filesystem::directory_iterator(directory))
		{
			files.push_back(entry.path());
		}
		std::sort(files.begin(), files.end());
		return files;
	}

	// 접두사로 시작하는 행들
	std::vector<std::string> FindRows(const std::vector<std::string> &lines, const std::string &prefix)
	{
		std::vector<std::string> rows;
		for (const auto &line : lines)
		{
			if (line.starts_with(prefix))
			{
				rows.push_back(line);
			}
		}
		return rows;
	}

	std::filesystem::path MakeDirectory(const char *pName)
	{
		const auto directory = std::filesystem::current_path() / "ProfilerTestOutput" / pName;
		std::filesystem::remove_all(directory);
		return directory;
	}

	// 측정 자리마다 정적 객체 하나. 프로세스 전체에서 번호가 정해지므로 모든 CSV에 행이 생긴다.
	CProfilePoint &BucketPoint()
	{
		static CProfilePoint s_point("Test.Buckets");
		return s_point;
	}

	CProfilePoint &PollPoint()
	{
		static CProfilePoint s_point("Test.Poll");
		return s_point;
	}

	CProfilePoint &ConcurrentPoint()
	{
		static CProfilePoint s_point("Test.Concurrent");
		return s_point;
	}

	enum class ETestRequest : std::uint16_t
	{
		None = 0,
		Load = 1,
		Save = 2,
	};

	// 측정하지 않는 값(None)은 nullptr
	const char *ToString(ETestRequest request) noexcept
	{
		switch (request)
		{
		case ETestRequest::Load:
			return "Test.Load";
		case ETestRequest::Save:
			return "Test.Save";
		default:
			return nullptr;
		}
	}

	PROFILE_INIT(s_requestPoints, ETestRequest, 3, ToString);

	// 구간별 건수·백분위·최대값과 CSV 머리줄. 주기 0이면 Stop 때 한 번만 쓴다. 기록이 없는 자리는 행을 쓰지 않는다.
	void ChecksBucketsAndCsv()
	{
		const auto directory = MakeDirectory("buckets");
		CProfiler profiler;
		MHLib::utils::g_pProfiler = &profiler;
		Check(profiler.Start(directory, 0s), "start");
		for (const auto elapsed : {5us, 20us, 20us, 3000us, 200000us})
		{
			BucketPoint().Record(elapsed);
		}
		(void)PollPoint();	// 기록 없이 등록만 된 측정 자리
		profiler.Stop();
		profiler.Stop();
		MHLib::utils::g_pProfiler = nullptr;
		const auto files = ListCsv(directory);
		Check(files.size() == 1, "interval 0 writes once on Stop");
		if (files.size() != 1)
		{
			return;
		}
		const auto lines = ReadLines(files[0]);
		Check(!lines.empty() && lines[0] == "thread_id,section,count,total_us,mean_us,p50_us,p95_us,p99_us,max_us,le_10us,le_25us,"
			"le_50us,le_100us,le_250us,le_500us,le_1000us,le_2500us,le_5000us,le_10000us,le_25000us,le_50000us,le_100000us,"
			"over_100000us", "header");
		// 5건: p50은 25 µs 구간, p95·p99는 100 ms 초과 구간이라 최댓값으로 보고한다.
		const std::string values = "Test.Buckets,5,203045.0,40609.0,25.0,200000.0,200000.0,200000.0,1,2,0,0,0,0,0,0,1,0,0,0,0,1";
		Check(FindRows(lines, "all,Test.Buckets,") == std::vector<std::string>{"all," + values}, "all row");
		const std::string threadPrefix = std::to_string(GetCurrentThreadId()) + ",";
		Check(FindRows(lines, threadPrefix + "Test.Buckets,") == std::vector<std::string>{threadPrefix + values}, "thread row");
		Check(FindRows(lines, "all,Test.Poll,").empty() && FindRows(lines, threadPrefix + "Test.Poll,").empty(),
			"no rows without records");
	}

	// 주기가 지나야 Poll이 쓴다. 파일마다 그 주기의 값만 담는다. PROFILE_SCOPE로 기록한다.
	void WritesOnPollAfterInterval()
	{
		const auto directory = MakeDirectory("poll");
		CProfiler profiler;
		MHLib::utils::g_pProfiler = &profiler;
		Check(profiler.Start(directory, 1s), "start periodic");
		{
			PROFILE_SCOPE("Test.Scope");
		}
		profiler.Poll();
		Check(ListCsv(directory).empty(), "no file before the interval");
		std::this_thread::sleep_for(1100ms);
		profiler.Poll();
		profiler.Poll();
		Check(ListCsv(directory).size() == 1, "one file after the interval");
		profiler.Stop();
		MHLib::utils::g_pProfiler = nullptr;
		const auto files = ListCsv(directory);
		Check(files.size() == 2, "periodic file and final file");
		if (files.size() != 2)
		{
			return;
		}
		Check(FindRows(ReadLines(files.front()), "all,Test.Scope,1,").size() == 1, "first file has the record");
		Check(FindRows(ReadLines(files.back()), "all,Test.Scope,").empty(), "final file starts from zero");
	}

	// 여러 스레드가 동시에 기록해도 건수가 빠지지 않는다. 스레드마다 자기 행이 생긴다.
	void CountsConcurrentRecords()
	{
		const auto directory = MakeDirectory("concurrent");
		CProfiler profiler;
		MHLib::utils::g_pProfiler = &profiler;
		Check(profiler.Start(directory, 0s), "start concurrent");
		constexpr int kThreadCount = 4;
		constexpr int kRecordCount = 10000;
		std::vector<std::thread> threads;
		for (int thread = 0; thread < kThreadCount; ++thread)
		{
			threads.emplace_back([]()
				{
					for (int record = 0; record < kRecordCount; ++record)
					{
						ConcurrentPoint().Record(1us);
					}
				});
		}
		for (auto &thread : threads)
		{
			thread.join();
		}
		profiler.Stop();
		MHLib::utils::g_pProfiler = nullptr;
		const auto files = ListCsv(directory);
		Check(files.size() == 1, "concurrent file");
		if (files.size() != 1)
		{
			return;
		}
		const auto lines = ReadLines(files[0]);
		Check(FindRows(lines, "all,Test.Concurrent,40000,").size() == 1, "concurrent all count");
		Check(std::count_if(lines.begin(), lines.end(), [](const std::string &line)
			{
				return line.find(",Test.Concurrent,10000,") != std::string::npos && !line.starts_with("all,");
			}) == kThreadCount, "one row per thread");
	}

	// PROFILE_SCOPE의 out 인자와 enum 표: 값마다 행이 나뉘고 경과 시간을 돌려받는다.
	void RecordsByEnumWithElapsed()
	{
		const auto directory = MakeDirectory("enum");
		CProfiler profiler;
		MHLib::utils::g_pProfiler = &profiler;
		Check(profiler.Start(directory, 0s), "start enum");
		std::chrono::steady_clock::duration scopeElapsed{};
		{
			PROFILE_SCOPE("Test.Elapsed", scopeElapsed);
			std::this_thread::sleep_for(2ms);
		}
		Check(scopeElapsed >= 2ms, "scope elapsed");
		std::chrono::steady_clock::duration loadElapsed{};
		for (const ETestRequest request : {ETestRequest::Load, ETestRequest::Load, ETestRequest::Save})
		{
			if (request == ETestRequest::Load)
			{
				PROFILE_SCOPE_ENUM(s_requestPoints, request, loadElapsed);
				std::this_thread::sleep_for(1ms);
			}
			else
			{
				PROFILE_SCOPE_ENUM(s_requestPoints, request);
			}
		}
		Check(loadElapsed >= 1ms, "enum elapsed");
		profiler.Stop();
		MHLib::utils::g_pProfiler = nullptr;
		const auto files = ListCsv(directory);
		Check(files.size() == 1, "enum file");
		if (files.size() != 1)
		{
			return;
		}
		const auto lines = ReadLines(files[0]);
		Check(FindRows(lines, "all,Test.Elapsed,1,").size() == 1, "elapsed row");
		Check(FindRows(lines, "all,Test.Load,2,").size() == 1, "load row");
		Check(FindRows(lines, "all,Test.Save,1,").size() == 1, "save row");
	}
}

int main()
{
	ChecksBucketsAndCsv();
	WritesOnPollAfterInterval();
	CountsConcurrentRecords();
	RecordsByEnumWithElapsed();
	if (g_failureCount != 0)
	{
		return 1;
	}
	std::printf("PASS profiler\n");
	return 0;
}
