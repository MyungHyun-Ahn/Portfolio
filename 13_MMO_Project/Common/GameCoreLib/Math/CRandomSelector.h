#pragma once

namespace GameCoreLib::Math
{
	// 가중치에 따라 값 하나를 무작위로 뽑는다. 값을 모두 등록해 두고 여러 번 뽑는다.
	// 예를 들어 물기를 70, 할퀴기를 30으로 등록하면 물기가 70 %, 할퀴기가 30 %로 나온다. 가중치의 합이 100일 필요는 없다.
	// 뽑기는 등록한 내용을 바꾸지 않는다. 등록을 마친 뒤에는 여러 스레드가 함께 뽑아도 된다.
	template<typename TKey>
	class CRandomSelector final
	{
	public:
		// 가중치가 0인 값은 뽑히지 않는다. 가중치의 합은 int32에 담을 수 있어야 한다.
		void RegisterKey(const TKey &key, std::uint32_t weight)
		{
			m_totalWeight += weight;
			m_keys.push_back(key);
			m_rangeEnds.push_back(m_totalWeight);
		}

		// 가중치가 1 이상인 값을 하나 이상 등록한 뒤에 부른다.
		[[nodiscard]]
		const TKey &SelectKey() const
		{
			// 0부터 가중치의 합 앞까지에서 수 하나를 뽑고, 그 수가 들어간 구간의 값을 고른다.
			// 구간의 끝은 그 구간에 들어가지 않으므로, 뽑은 수보다 끝이 큰 첫 구간이다.
			const auto pick = static_cast<std::uint32_t>(RandomInt(0, static_cast<std::int32_t>(m_totalWeight) - 1));
			const auto rangeEnd = std::upper_bound(m_rangeEnds.begin(), m_rangeEnds.end(), pick);
			return m_keys[static_cast<std::size_t>(rangeEnd - m_rangeEnds.begin())];
		}

	private:
		std::vector<TKey> 				m_keys;
		// m_keys와 같은 순서로, 값마다 차지하는 구간의 끝이다. 가중치를 차례로 더한 값이다.
		// 가중치가 70, 30이면 70, 100이다. 첫 값의 구간은 0~69, 둘째 값의 구간은 70~99다.
		std::vector<std::uint32_t> 		m_rangeEnds;
		std::uint32_t 					m_totalWeight{};
	};
}
