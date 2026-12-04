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
		}
	};
}
