#pragma once

namespace DummyClient::Move
{
	// 이동 행동의 집계. 앱 워커별로 하나씩 두고 그 워커에서만 갱신한다.
	struct SMoveStats
	{
		inline static constexpr std::array<DWORD, 10> kSyncDistanceBucketUpperCm{10, 25, 50, 100, 150, 200, 300, 500, 1000, 2000};
		inline static constexpr std::array<UINT64, 14> kResponseTimeBucketUpperMicroseconds{
			250, 500, 1000, 2000, 5000, 10000, 20000, 50000, 100000, 200000, 333000, 500000, 1000000, 2000000};

		UINT64 m_requested = 0;		// 보낸 이동 요청 (방향 전환, 꺾이는 점의 다음 구간 포함)
		UINT64 m_redirected = 0;	// 그중 이동 중에 보낸 방향 전환
		UINT64 m_stopped = 0;		// 이동 중에 보낸 정지 (requested에 포함)
		UINT64 m_arrived = 0;
		UINT64 m_responded = 0;		// 대기 중인 요청과 짝지은 응답
		UINT64 m_rejected = 0;		// 살아 있을 때 받은 거절 (실패로 끝난다)
		UINT64 m_rejectedByDeath = 0;	// 죽은 뒤에 받은 거절
		UINT64 m_unexpectedResponses = 0;	// 대기 중인 요청이 없는데 온 응답
		UINT64 m_unanswered = 0;	// Ready에서 벗어날 때 응답을 받지 못한 요청
		UINT64 m_abandoned = 0;		// 강제 종료로 응답을 기다리지 않고 버린 요청
		UINT64 m_responseTimeSumMicroseconds = 0;
		UINT64 m_responseTimeMaxMicroseconds = 0;
		std::array<UINT64, kResponseTimeBucketUpperMicroseconds.size() + 1> m_responseTimeBuckets{};
		UINT64 m_syncReceived = 0;	// 내 캐릭터 대상 보정 통지
		UINT64 m_syncApplied = 0;	// 그중 위치를 실제로 고친 보정 (미응답 1건일 때)
		double m_syncDistanceSumCm = 0;
		double m_syncDistanceMaxCm = 0;
		std::array<UINT64, kSyncDistanceBucketUpperCm.size() + 1> m_syncDistanceBuckets{};

		// 송신부터 응답 처리까지의 시간. 앱 워커의 Tick 간격만큼 늦게 잡힐 수 있다.
		void RecordResponseTime(UINT64 elapsedMicroseconds) noexcept
		{
			m_responseTimeSumMicroseconds += elapsedMicroseconds;
			if (elapsedMicroseconds > m_responseTimeMaxMicroseconds)
			{
				m_responseTimeMaxMicroseconds = elapsedMicroseconds;
			}
			const size_t bucketCount = kResponseTimeBucketUpperMicroseconds.size();
			size_t index = 0;
			while (index < bucketCount && elapsedMicroseconds > kResponseTimeBucketUpperMicroseconds[index])
			{
				++index;
			}
			++m_responseTimeBuckets[index];
		}

		// 백분위는 해당 구간의 상한으로 보고한다. 실측 최댓값을 넘지 않게 자른다.
		[[nodiscard]]
		UINT64 GetResponseTimePercentileMicroseconds(UINT64 percentile) const noexcept
		{
			const UINT64 rank = (m_responded * percentile + 99) / 100;
			const size_t bucketCount = kResponseTimeBucketUpperMicroseconds.size();
			UINT64 count = 0;
			for (size_t index = 0; index < bucketCount; ++index)
			{
				count += m_responseTimeBuckets[index];
				if (count >= rank)
				{
					return (std::min)(kResponseTimeBucketUpperMicroseconds[index], m_responseTimeMaxMicroseconds);
				}
			}
			return m_responseTimeMaxMicroseconds;
		}

		// 보정 거리는 받은 보정 전체(적용 여부 무관)로 센다. 서버와 벌어진 정도를 보는 값이기 때문이다.
		void RecordSync(double distanceCm, bool isApplied) noexcept
		{
			++m_syncReceived;
			if (isApplied)
			{
				++m_syncApplied;
			}
			m_syncDistanceSumCm += distanceCm;
			if (distanceCm > m_syncDistanceMaxCm)
			{
				m_syncDistanceMaxCm = distanceCm;
			}
			const size_t bucketCount = kSyncDistanceBucketUpperCm.size();
			size_t index = 0;
			while (index < bucketCount && distanceCm > kSyncDistanceBucketUpperCm[index])
			{
				++index;
			}
			++m_syncDistanceBuckets[index];
		}

		void Merge(const SMoveStats &stats) noexcept
		{
			m_requested += stats.m_requested;
			m_redirected += stats.m_redirected;
			m_stopped += stats.m_stopped;
			m_arrived += stats.m_arrived;
			m_responded += stats.m_responded;
			m_rejected += stats.m_rejected;
			m_rejectedByDeath += stats.m_rejectedByDeath;
			m_unexpectedResponses += stats.m_unexpectedResponses;
			m_unanswered += stats.m_unanswered;
			m_abandoned += stats.m_abandoned;
			m_responseTimeSumMicroseconds += stats.m_responseTimeSumMicroseconds;
			if (stats.m_responseTimeMaxMicroseconds > m_responseTimeMaxMicroseconds)
			{
				m_responseTimeMaxMicroseconds = stats.m_responseTimeMaxMicroseconds;
			}
			const size_t responseBucketCount = m_responseTimeBuckets.size();
			for (size_t index = 0; index < responseBucketCount; ++index)
			{
				m_responseTimeBuckets[index] += stats.m_responseTimeBuckets[index];
			}
			m_syncReceived += stats.m_syncReceived;
			m_syncApplied += stats.m_syncApplied;
			m_syncDistanceSumCm += stats.m_syncDistanceSumCm;
			if (stats.m_syncDistanceMaxCm > m_syncDistanceMaxCm)
			{
				m_syncDistanceMaxCm = stats.m_syncDistanceMaxCm;
			}
			const size_t bucketCount = m_syncDistanceBuckets.size();
			for (size_t index = 0; index < bucketCount; ++index)
			{
				m_syncDistanceBuckets[index] += stats.m_syncDistanceBuckets[index];
			}
		}
	};
}
