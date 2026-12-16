#pragma once

// 게임 데이터 열거형과 서버 테이블(CMonsterTable, CCharacterBaseStatsTable)을 먼저 포함한 곳에서 쓴다.

namespace GameData::Server
{
	// 객체 종류에서 가장 큰 몸 반지름이다. 값은 각 테이블이 적재할 때(Init) 계산하고, 여기서는 종류에 맞는 테이블로 넘기기만 한다.
	// 서버의 겹침 질의(CMap::ForEachObjectInArea)가 후보를 찾을 사각형을 이만큼 넓힌다.
	// 감지되는 종류를 더하면 여기에 case를 더한다. 몸이 없는 종류는 0이다.
	[[nodiscard]]
	inline std::uint32_t GetMaxBodyRadiusCm(EObjectType objectType) noexcept
	{
		switch (objectType)
		{
		case EObjectType::Monster:
			return Monster::CMonsterTable::GetMaxHitRadiusCm();
		case EObjectType::Character:
			return Player::CCharacterBaseStatsTable::GetMaxBodyRadiusCm();
		default:
			return 0;
		}
	}
}
