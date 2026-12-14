#pragma once

namespace GameCoreLib::Combat
{
	// 스킬 한 번이 대상 하나에게 주는 피해다. 서버의 피해 적용과 클라이언트의 예측이 같은 코드를 쓴다.
	// 공식은 이 함수에만 둔다. 공식을 바꿀 때 고치는 곳은 여기와 Tests/GameCore/DamageTests.cpp다.
	// - 피해 = max(1, attack × damagePercent / 100 − defense). 정수 계산이고 나눗셈은 버린다. 난수는 없다.
	// - damagePercent는 Skill 표의 값이다. 100이 공격력 그대로다.
	// - 방어력이 더 커도 1은 들어간다. 결과가 uint32를 넘으면 uint32의 최댓값이다.
	[[nodiscard]]
	std::uint32_t CalculateDamage(std::uint32_t attack, std::uint32_t damagePercent, std::uint32_t defense) noexcept;
}
