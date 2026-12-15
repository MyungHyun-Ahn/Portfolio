#pragma once

namespace GameClientLib
{
	inline constexpr size_t kMaxLoginIdUnits = 20;

	// ASCII 영문 대소문자·숫자·'_'만 1~20자 허용한다. 전각 문자 등은 거절한다. 서버의 HandleReqLogin과 같은 규칙이다.
	inline bool IsValidLoginId(std::wstring_view id) noexcept
	{
		if (id.empty() || id.size() > kMaxLoginIdUnits)
		{
			return false;
		}
		for (wchar_t unit : id)
		{
			const bool isDigit = unit >= L'0' && unit <= L'9';
			const bool isLetter = (unit >= L'A' && unit <= L'Z') || (unit >= L'a' && unit <= L'z');
			if (!isDigit && !isLetter && unit != L'_')
			{
				return false;
			}
		}
		return true;
	}
}
