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

		// 서버 쪽 열은 MonsterId뿐이라 확인할 규칙이 없다. 스탯 열은 전투 작업에서 더한다.
		[[nodiscard]]
		bool Validate() const override
		{
			return true;
		}
	};
}
