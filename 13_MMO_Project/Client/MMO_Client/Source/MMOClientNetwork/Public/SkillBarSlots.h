#pragma once

#include "CoreTypes.h"

namespace MMOSkillBar
{
	// Skill 표에는 단축키와 아이콘이 없다. 행 순서가 아닌 명시한 SkillId로 연결한다.
	struct FSlot
	{
		const TCHAR* Key;
		uint32 SkillId; // 0이면 입력과 재사용 대기 표시가 없는 슬롯이다.
		const TCHAR* Icon;
	};

	inline constexpr FSlot Slash{TEXT("Q"), 1, TEXT("Q_single_slash")};
	inline constexpr FSlot Sweep{TEXT("W"), 2, TEXT("W_wide_sweep")};
	inline constexpr FSlot Pierce{TEXT("E"), 3, TEXT("E_piercing_thrust")};
	inline constexpr FSlot Pillar{TEXT("R"), 4, TEXT("R_fire_pillar")};
	inline constexpr FSlot Whirlwind{TEXT("A"), 5, TEXT("A_spinning_slash")};
	inline constexpr FSlot Fireball{TEXT("S"), 6, TEXT("S_fireball")};
	inline constexpr FSlot Slots[] = {
		Slash, Sweep, Pierce, Pillar,
		Whirlwind, Fireball,
		{TEXT("D"), 0, nullptr}, {TEXT("F"), 0, nullptr}
	};
}
