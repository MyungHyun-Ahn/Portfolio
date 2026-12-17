#pragma once

namespace GameData::Client::Player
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

		// 단일 행을 기본 행으로 기억한다. 서버 테이블과 같은 규칙이다.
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

		// 클라이언트는 Shared 열(이동 속도, 몸 반지름)만 받는다. 서버와 같이 단일 행이고 두 값 모두 0보다 커야 한다.
		[[nodiscard]]
		bool Validate() const override
		{
			if (GetRows().size() != 1)
			{
				return false;
			}
			const auto &row = GetRows().begin()->second;
			return row.GetMoveSpeedCmPerSecond() > 0 && row.GetBodyRadiusCm() > 0;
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
