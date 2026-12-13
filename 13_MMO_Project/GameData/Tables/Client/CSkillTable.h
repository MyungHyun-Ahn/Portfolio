#pragma once

#include "../Common/AssetPathRules.h"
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
			m_objectMaterialAssetPaths.clear();
			for (const auto &entry : GetRows())
			{
				const auto &materialPath = entry.second.GetObjectMaterialAssetPath();
				if (materialPath.has_value())
				{
					m_objectMaterialAssetPaths.push_back(&*materialPath);
				}
			}
			return true;
		}

		// 현재 묶음에서 객체 재질 경로를 적은 스킬의 경로. 진입 때 미리 읽는 데 쓴다. 묶음이 없으면 nullptr이다.
		[[nodiscard]]
		static const std::vector<const std::string*>* GetObjectMaterialAssetPaths() noexcept
		{
			const auto* pTable = static_cast<const CSkillTable*>(GetCurrentTable());
			return pTable != nullptr ? &pTable->m_objectMaterialAssetPaths : nullptr;
		}

		// 열 조합이 맞고 표시 이름의 문자열 키가 있는 행을 가리켜야 한다. 조합 규칙은 서버와 같은 함수로 본다.
		// 이펙트 ID가 Effect 표를 가리키는지는 생성기가 확인한다. 객체 재질 경로를 적었다면 프로젝트 에셋의 오브젝트 경로여야 한다.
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
				const auto &materialPath = row.GetObjectMaterialAssetPath();
				if (materialPath.has_value() && !IsAssetObjectPath(*materialPath))
				{
					return false;
				}
			}
			return true;
		}

	private:
		std::vector<const std::string*> m_objectMaterialAssetPaths;
	};
}
