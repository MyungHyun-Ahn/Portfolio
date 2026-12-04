#pragma once

namespace Game
{
	// 시야 검증기의 집계. 앱 워커별로 하나씩 두고 그 워커에서만 갱신한다.
	// 수신 수와 보이는 객체 수는 대상 닉네임이 BOT_PREFIX로 시작하는지로 봇·사람을 나눈다.
	struct SViewStats
	{
		enum EOwner : size_t
		{
			Bot,
			Human,
			OwnerCount
		};
		using TOwnerCounts = std::array<UINT64, OwnerCount>;
		// 루프백 정상값은 0 또는 고정 스텝 한 칸(약 22.5 cm)이라 낮은 구간을 잘게 나눈다.
		inline static constexpr std::array<DWORD, 12> kDriftBucketUpperCm{1, 5, 10, 25, 50, 100, 150, 200, 300, 500, 1000, 2000};

		TOwnerCounts m_spawns{};
		TOwnerCounts m_despawns{};
		TOwnerCounts m_moveStarts{};
		TOwnerCounts m_moveStops{};
		UINT64 m_visibleSamples = 0;		// 고정 스텝마다 뜬 표본 수
		TOwnerCounts m_visibleSum{};
		TOwnerCounts m_visibleMax{};
		std::array<UINT64, 3> m_inconsistencies{};	// EObservedInconsistency 순서
		// 같은 닉네임이 서로 다른 객체로 동시에 보이게 된 횟수(자기 닉네임의 이전 캐릭터 포함). 실패로 보지 않는다.
		UINT64 m_duplicateNicknameVisible = 0;
		// 관찰자 화면 오차 (봇 대상만)
		UINT64 m_driftCount = 0;
		UINT64 m_driftExceeded = 0;
		double m_driftSumCm = 0;
		double m_driftMaxCm = 0;
		std::array<UINT64, kDriftBucketUpperCm.size() + 1> m_driftBuckets{};

		void RecordDrift(double distanceCm) noexcept
		{
			++m_driftCount;
			m_driftSumCm += distanceCm;
			m_driftMaxCm = (std::max)(m_driftMaxCm, distanceCm);
			const size_t bucketCount = kDriftBucketUpperCm.size();
			size_t index = 0;
			while (index < bucketCount && distanceCm > kDriftBucketUpperCm[index])
			{
				++index;
			}
			++m_driftBuckets[index];
		}

		// 백분위는 해당 구간의 상한으로 보고한다. 실측 최댓값을 넘지 않게 자른다.
		[[nodiscard]]
		double GetDriftPercentileCm(UINT64 percentile) const noexcept
		{
			const UINT64 rank = (m_driftCount * percentile + 99) / 100;
			const size_t bucketCount = kDriftBucketUpperCm.size();
			UINT64 count = 0;
			for (size_t index = 0; index < bucketCount; ++index)
			{
				count += m_driftBuckets[index];
				if (count >= rank)
				{
					return (std::min)(static_cast<double>(kDriftBucketUpperCm[index]), m_driftMaxCm);
				}
			}
			return m_driftMaxCm;
		}

		void RecordVisible(UINT64 botCount, UINT64 humanCount) noexcept
		{
			++m_visibleSamples;
			const TOwnerCounts counts{botCount, humanCount};
			for (size_t owner = 0; owner < OwnerCount; ++owner)
			{
				m_visibleSum[owner] += counts[owner];
				m_visibleMax[owner] = (std::max)(m_visibleMax[owner], counts[owner]);
			}
		}

		void Merge(const SViewStats &stats) noexcept
		{
			for (size_t owner = 0; owner < OwnerCount; ++owner)
			{
				m_spawns[owner] += stats.m_spawns[owner];
				m_despawns[owner] += stats.m_despawns[owner];
				m_moveStarts[owner] += stats.m_moveStarts[owner];
				m_moveStops[owner] += stats.m_moveStops[owner];
				m_visibleSum[owner] += stats.m_visibleSum[owner];
				m_visibleMax[owner] = (std::max)(m_visibleMax[owner], stats.m_visibleMax[owner]);
			}
			m_visibleSamples += stats.m_visibleSamples;
			const size_t kindCount = m_inconsistencies.size();
			for (size_t kind = 0; kind < kindCount; ++kind)
			{
				m_inconsistencies[kind] += stats.m_inconsistencies[kind];
			}
			m_duplicateNicknameVisible += stats.m_duplicateNicknameVisible;
			m_driftCount += stats.m_driftCount;
			m_driftExceeded += stats.m_driftExceeded;
			m_driftSumCm += stats.m_driftSumCm;
			m_driftMaxCm = (std::max)(m_driftMaxCm, stats.m_driftMaxCm);
			const size_t bucketCount = m_driftBuckets.size();
			for (size_t index = 0; index < bucketCount; ++index)
			{
				m_driftBuckets[index] += stats.m_driftBuckets[index];
			}
		}
	};
}
