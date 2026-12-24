#pragma once

namespace GameData::Server::Monster
{
	class CMonsterTable final : public CMonsterTableBase
	{
	public:
		// 가장 큰 몸 반지름이다. 겹침 질의(CMap::ForEachObjectInArea)가 모양을 감싸는 사각형을 이만큼 넓혀, 중심은 밖이지만 몸이 걸치는 몬스터를 놓치지 않는다.
		// 묶음이 없으면 0이다.
		[[nodiscard]]
		static std::uint32_t GetMaxHitRadiusCm() noexcept
		{
			const auto* pTable = static_cast<const CMonsterTable*>(GetCurrentTable());
			if (pTable == nullptr)
			{
				return 0;
			}
			return pTable->m_maxHitRadiusCm;
		}

		// 현재 묶음의 모든 몬스터 행이다. 뒤에 포함되는 CMonsterSkillTable이 스킬이 없는 몬스터를 찾을 때 쓴다.
		[[nodiscard]]
		static const std::unordered_map<std::uint32_t, SMonsterRow>* FindAllRows() noexcept
		{
			const auto* pTable = static_cast<const CMonsterTable*>(GetCurrentTable());
			return pTable == nullptr ? nullptr : &pTable->GetRows();
		}

		// 모든 테이블을 읽은 뒤 필요한 파생 데이터를 준비한다.
		[[nodiscard]]
		bool Init() override
		{
			m_maxHitRadiusCm = 0;
			for (const auto& entry : GetRows())
			{
				m_maxHitRadiusCm = (std::max)(m_maxHitRadiusCm, entry.second.GetHitRadiusCm());
			}
			return true;
		}

		// 체력이 0인 몬스터는 나오자마자 죽은 것이고, 몸 반지름이 0이면 판정에서 점이 된다. 둘 다 1 이상이어야 한다.
		// 이동 속도가 0이면 쫓아가지 못한다. 추적 한계가 인식 범위보다 짧으면 알아챈 플레이어에게 닿기도 전에 돌아간다.
		[[nodiscard]]
		bool Validate() const override
		{
			for (const auto &entry : GetRows())
			{
				const auto &row = entry.second;
				if (row.GetMaxHp() == 0 || row.GetHitRadiusCm() == 0)
				{
					return false;
				}
				if (row.GetMoveSpeedCmPerSec() == 0 || row.GetChaseRangeCm() < row.GetDetectRangeCm())
				{
					return false;
				}
			}
			return true;
		}

	private:
		std::uint32_t m_maxHitRadiusCm{};
	};
}
