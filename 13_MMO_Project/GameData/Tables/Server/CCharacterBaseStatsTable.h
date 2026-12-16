#pragma once

namespace GameData::Server::Player
{
	class CCharacterBaseStatsTable final : public CCharacterBaseStatsTableBase
	{
	public:
		~CCharacterBaseStatsTable() override
		{
			if (m_ownsDefault)
			{
				sm_defaultId = 0;
			}
		}

		[[nodiscard]]
		bool Init() override
		{
			if (GetRows().size() == 1)
			{
				const auto &entry = *GetRows().begin();
				// 독립 검증용 테이블은 현재 묶음의 기본 키를 바꾸지 않는다.
				if (Find(entry.first) == &entry.second)
				{
					sm_defaultId = entry.first;
					m_ownsDefault = true;
				}
			}
			return true;
		}
		[[nodiscard]]
		bool Validate() const override
		{
			// 캐릭터 유형별 선택이 생기기 전에는 단일 행만 기본값으로 허용한다.
			if (GetRows().size() != 1)
			{
				return false;
			}
			const auto &row = GetRows().begin()->second;
			// 몸 반지름이 0이면 판정에서 점이 된다.
			return row.GetMaxHp() > 0 && row.GetMoveSpeedCmPerSecond() > 0 && row.GetBodyRadiusCm() > 0;
		}

		[[nodiscard]]
		static const SCharacterBaseStatsRow *FindDefault()
		{
			return Find(sm_defaultId);
		}

	private:
		inline static std::uint32_t sm_defaultId{};
		bool m_ownsDefault{};
	};
}
