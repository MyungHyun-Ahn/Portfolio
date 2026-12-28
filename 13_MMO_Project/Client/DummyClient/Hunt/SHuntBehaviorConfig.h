#pragma once

namespace DummyClient::Hunt
{
	// Hunt 구역 설정. 시야 안의 몬스터 하나를 골라 따라가며, 닿는 거리에 있으면 목록의 스킬 중 쓸 수 있는 것을 쓴다.
	struct SHuntBehaviorConfig
	{
		bool m_isEnabled = false;
		// 대상이 없을 때(죽었거나 시야에 몬스터가 없을 때) 다시 찾는 간격. 스킬 시도 간격은 목록에서 가장 짧은 쿨타임이다.
		DWORD m_targetSearchIntervalMilliseconds = 1000;
		// 쓸 스킬 ID. 스킬이 늘면 설정에만 더한다. 쿨타임·사거리·대상 확인은 공용 RequestSkill이 한다.
		std::vector<std::uint32_t> m_skillIds;
	};
}
