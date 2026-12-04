#pragma once

namespace MHLib::utils
{
	class IExecutionTimeSink
	{
	public:
		virtual ~IExecutionTimeSink() = default;

		// 측정한 경과 시간을 기록한다.
		virtual void Record(std::chrono::steady_clock::duration elapsed) noexcept = 0;
	};

	class CScopedExecutionTimer final
	{
	public:
		// 기록 대상은 타이머보다 오래 살아야 한다.
		explicit CScopedExecutionTimer(IExecutionTimeSink &sink) noexcept
			: m_sink(sink)
			, m_start(std::chrono::steady_clock::now())
		{
		}

		// 기록과 함께 경과 시간을 outElapsed에도 쓴다. outElapsed는 스코프가 끝난 뒤에 읽는다.
		CScopedExecutionTimer(IExecutionTimeSink &sink, std::chrono::steady_clock::duration &outElapsed) noexcept
			: m_sink(sink)
			, m_pOutElapsed(&outElapsed)
			, m_start(std::chrono::steady_clock::now())
		{
		}

		// 스코프를 벗어날 때 경과 시간을 한 번 기록한다.
		~CScopedExecutionTimer() noexcept
		{
			const auto elapsed = std::chrono::steady_clock::now() - m_start;
			m_sink.Record(elapsed);
			if (m_pOutElapsed != nullptr)
			{
				*m_pOutElapsed = elapsed;
			}
		}

		CScopedExecutionTimer(const CScopedExecutionTimer &) = delete;
		CScopedExecutionTimer &operator=(const CScopedExecutionTimer &) = delete;

	private:
		IExecutionTimeSink &m_sink;
		std::chrono::steady_clock::duration *m_pOutElapsed = nullptr;
		const std::chrono::steady_clock::time_point m_start;
	};
}