#pragma once

#include "../Common/SkillRowRules.h"

namespace GameData::Client::Skill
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

		// 열 조합이 맞고 표시 이름의 문자열 키가 있는 행을 가리켜야 한다. 조합 규칙은 서버와 같은 함수로 본다.
		[[nodiscard]]
		bool Validate() const override
		{
			for (const auto &entry : GetRows())
			{
				const auto &row = entry.second;
				if (!IsValidSkillRow(row) || Localization::CStringTableBase::Find(row.GetNameStringId()) == nullptr)
				{
					return false;
				}
			}
			return true;
		}
	};
}
