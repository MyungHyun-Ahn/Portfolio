#pragma once

namespace GameData::Client::Player
{
	class CCharacterBaseStatsTable final : public CCharacterBaseStatsTableBase
	{
	public:
		// 모든 테이블을 읽은 뒤 필요한 파생 데이터를 준비한다.
		[[nodiscard]]
		bool Init() override
		{
			return true;
		}

		// 클라이언트는 이동 속도만 받는다. 서버와 같이 단일 행이고 속도가 0보다 커야 한다.
		[[nodiscard]]
		bool Validate() const override
		{
			if (GetRows().size() != 1)
			{
				return false;
			}
			return GetRows().begin()->second.GetMoveSpeedCmPerSecond() > 0;
		}
	};
}
