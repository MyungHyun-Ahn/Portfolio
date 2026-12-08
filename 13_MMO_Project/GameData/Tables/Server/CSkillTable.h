#pragma once

#include "../Common/SkillRowRules.h"

namespace GameData::Server::Skill
{
	class CSkillTable final : public CSkillTableBase
	{
	public:
		// 모든 테이블을 읽은 뒤 필요한 파생 데이터를 준비한다.
		[[nodiscard]]
		bool Init() override
		{
			return true;
		}

		// 열 조합이 맞고 피해 배율이 0이 아니어야 한다. 조합 규칙은 클라이언트와 같은 함수로 본다.
		[[nodiscard]]
		bool Validate() const override
		{
			for (const auto &entry : GetRows())
			{
				const auto &row = entry.second;
				if (!IsValidSkillRow(row) || row.GetDamagePercent() == 0)
				{
					return false;
				}
			}
			return true;
		}
	};
}
