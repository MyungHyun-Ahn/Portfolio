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

		// 가장 큰 몸 반지름이다. 겹침 질의(CMap::ForEachObjectInArea)가 모양을 감싸는 사각형을 이만큼 넓혀,
		// 중심은 밖이지만 몸이 걸치는 캐릭터를 놓치지 않는다. 묶음이 없으면 0이다.
		[[nodiscard]]
		static std::uint32_t GetMaxBodyRadiusCm() noexcept
		{
			const auto* pTable = static_cast<const CCharacterBaseStatsTable*>(GetCurrentTable());
			if (pTable == nullptr)
			{
				return 0;
			}
			return pTable->m_maxBodyRadiusCm;
		}

		[[nodiscard]]
		bool Init() override
		{
			// 지금은 한 행이지만 캐릭터 유형별 행이 생겨도 맞도록 모든 행에서 고른다.
			m_maxBodyRadiusCm = 0;
			for (const auto &entry : GetRows())
			{
				m_maxBodyRadiusCm = (std::max)(m_maxBodyRadiusCm, entry.second.GetBodyRadiusCm());
			}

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
		std::uint32_t m_maxBodyRadiusCm{};
		bool m_ownsDefault{};
	};
}
