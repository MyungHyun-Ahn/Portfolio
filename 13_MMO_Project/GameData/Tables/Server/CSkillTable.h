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

		// 열 조합이 맞고 피해 배율과 타수가 0이 아니어야 한다. 조합 규칙은 클라이언트와 같은 함수로 본다.
		// 타마다 NotiSkillHit의 hits 항목 하나를 쓰므로 대상 수 × 타수가 hits의 최대 개수를 넘을 수 없다(타수는 서버만 읽는다).
		[[nodiscard]]
		bool Validate() const override
		{
			for (const auto &entry : GetRows())
			{
				const auto &row = entry.second;
				const std::uint64_t hitCount = static_cast<std::uint64_t>(row.GetMaxTargetCount()) * row.GetAttackCount();
				if (!IsValidSkillRow(row) || row.GetDamagePercent() == 0 || row.GetAttackCount() == 0 || hitCount > kMaxSkillTargetCount)
				{
					return false;
				}
			}
			return true;
		}
	};
}
