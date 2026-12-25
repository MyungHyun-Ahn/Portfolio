#pragma once

namespace GameData::Server::Monster
{
	class CMonsterSkillTable final : public CMonsterSkillTableBase
	{
	public:
		using RowVec = std::vector<const SMonsterSkillRow *>;
		// 몬스터가 쓸 스킬의 ID를 비중(Weight)에 따라 뽑는다.
		using CSkillSelector = GameCoreLib::Math::CRandomSelector<std::uint32_t>;

		// 몬스터가 쓰는 스킬 목록이다. Monster 표에 있는 몬스터면 하나 이상 있다(Validate). 없는 몬스터면 nullptr이다.
		// 묶음을 내릴 때까지 유효하다.
		[[nodiscard]]
		static const RowVec *FindByMonsterId(std::uint32_t monsterId) noexcept
		{
			const auto *pTable = static_cast<const CMonsterSkillTable *>(GetCurrentTable());
			if (pTable == nullptr)
			{
				return nullptr;
			}
			const auto iter = pTable->m_rowsByMonster.find(monsterId);
			return iter == pTable->m_rowsByMonster.end() ? nullptr : &iter->second;
		}

		// 몬스터의 스킬을 모두 등록해 둔 뽑기다. 있고 없는 조건과 유효한 기간은 FindByMonsterId와 같다.
		[[nodiscard]]
		static const CSkillSelector *FindSkillSelector(std::uint32_t monsterId) noexcept
		{
			const auto *pTable = static_cast<const CMonsterSkillTable *>(GetCurrentTable());
			if (pTable == nullptr)
			{
				return nullptr;
			}
			const auto iter = pTable->m_skillSelectorsByMonster.find(monsterId);
			return iter == pTable->m_skillSelectorsByMonster.end() ? nullptr : &iter->second;
		}

		// 모든 테이블을 읽은 뒤 몬스터별 스킬 목록과 뽑기를 만든다.
		[[nodiscard]]
		bool Init() override
		{
			m_rowsByMonster.clear();
			m_skillSelectorsByMonster.clear();
			for (const auto &entry : GetRows())
			{
				const auto &row = entry.second;
				m_rowsByMonster[row.GetMonsterId()].push_back(&row);
				m_skillSelectorsByMonster[row.GetMonsterId()].RegisterKey(row.GetSkillId(), row.GetWeight());
			}
			return true;
		}

		// 있는 몬스터와 몬스터가 쓸 수 있는 스킬을 가리키고 비중이 1 이상이어야 한다.
		// 한 몬스터에 같은 스킬 행은 하나만 두고(비중으로 합친다), 비중의 합은 int32에 담겨야 한다. 모든 몬스터에 스킬이 하나 이상 있어야 한다.
		[[nodiscard]]
		bool Validate() const override
		{
			for (const auto &entry : GetRows())
			{
				const auto &row = entry.second;
				const auto *pSkill = Skill::CSkillTableBase::Find(row.GetSkillId());
				if (CMonsterTableBase::Find(row.GetMonsterId()) == nullptr || pSkill == nullptr || row.GetWeight() == 0)
				{
					return false;
				}
				if (!isUsableByMonster(*pSkill))
				{
					return false;
				}
			}
			for (const auto &monster : m_rowsByMonster)
			{
				const auto &rows = monster.second;
				std::uint64_t totalWeight = 0;
				for (std::size_t index = 0; index < rows.size(); ++index)
				{
					totalWeight += rows[index]->GetWeight();
					for (std::size_t other = index + 1; other < rows.size(); ++other)
					{
						if (rows[index]->GetSkillId() == rows[other]->GetSkillId())
						{
							return false;
						}
					}
				}
				// 뽑기(CRandomSelector)는 비중의 합을 int32로 다룬다.
				if (totalWeight > static_cast<std::uint64_t>((std::numeric_limits<std::int32_t>::max)()))
				{
					return false;
				}
			}
			const auto *pMonsters = CMonsterTable::FindAllRows();
			if (pMonsters == nullptr)
			{
				return false;
			}
			for (const auto &monster : *pMonsters)
			{
				if (!m_rowsByMonster.contains(monster.first))
				{
					return false;
				}
			}
			return true;
		}

	private:
		// 몬스터가 쓸 수 있는 스킬인지 본다.
		// - AutoTarget은 클라이언트가 맞을 대상을 골라 보내는 방식이라 쓸 수 없다. 같은 모양의 NonTarget을 쓴다.
		// - 맵에 객체를 남기는 스킬(지속 범위, 투사체)은 아직 쓸 수 없다. 섹터가 비활성이 되면 시전자의 갱신이 멈춰 그 객체도 멈춘다.
		// - 이동 잠금이 있어야 하고 시전보다 짧지 않아야 한다. 공격하는 동안 서 있어야 한다.
		[[nodiscard]]
		static bool isUsableByMonster(const Skill::SSkillRow &skill) noexcept
		{
			if (skill.GetTargeting() == SkillTargeting::AutoTarget || skill.GetSkillObjectType().has_value())
			{
				return false;
			}
			return skill.GetMoveLockMs() > 0 && skill.GetMoveLockMs() >= skill.GetCastTimeMs();
		}

	private:
		std::unordered_map<std::uint32_t, RowVec> 			m_rowsByMonster;
		std::unordered_map<std::uint32_t, CSkillSelector> 	m_skillSelectorsByMonster;
	};
}
