#pragma once

namespace GameData::Server::Monster
{
	class CMonsterTable final : public CMonsterTableBase
	{
	public:
		// 모든 테이블을 읽은 뒤 필요한 파생 데이터를 준비한다.
		[[nodiscard]]
		bool Init() override
		{
			return true;
		}

		// 체력이 0인 몬스터는 나오자마자 죽은 것이고, 몸 반지름이 0이면 판정에서 점이 된다. 둘 다 1 이상이어야 한다.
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
			}
			return true;
		}
	};
}
