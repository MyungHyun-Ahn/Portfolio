#pragma once

namespace GameData::Client::Localization
{
	// 표시 문자열이다. 다른 표는 글자 대신 StringId를 갖고, 클라이언트가 자기 언어로 찾는다.
	// 키는 100만 단위 대역으로 나눈다(0 시스템·UI, 1 몬스터, 2 NPC·프랍, 3 맵·지역). 대역은 약속이며 코드로 검사하지 않는다.
	class CStringTable final : public CStringTableBase
	{
	public:
		// 그 언어의 문자열이다. 없는 키나 모르는 언어면 nullptr이다. 묶음을 내릴 때까지 유효하다.
		[[nodiscard]]
		static const std::string* FindText(std::uint32_t stringId, Language language)
		{
			const auto* pRow = Find(stringId);
			if (pRow == nullptr)
			{
				return nullptr;
			}
			switch (language)
			{
			case Language::Korean:
				return &pRow->GetKo();
			case Language::English:
				return &pRow->GetEn();
			}
			return nullptr;
		}

		// 모든 테이블을 읽은 뒤 필요한 파생 데이터를 준비한다.
		[[nodiscard]]
		bool Init() override
		{
			return true;
		}

		// 모든 언어의 문자열이 채워져 있어야 한다. 번역이 빠진 행은 묶음 전체를 거절한다.
		[[nodiscard]]
		bool Validate() const override
		{
			for (const auto& entry : GetRows())
			{
				if (entry.second.GetKo().empty() || entry.second.GetEn().empty())
				{
					return false;
				}
			}
			return true;
		}
	};
}
