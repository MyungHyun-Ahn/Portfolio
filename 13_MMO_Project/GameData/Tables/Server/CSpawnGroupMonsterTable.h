#pragma once

namespace GameData::Server::Spawner
{
	class CSpawnGroupMonsterTable final : public CSpawnGroupMonsterTableBase
	{
	public:
		using RowVec = std::vector<const SSpawnGroupMonsterRow*>;

		// 그룹의 구성 행 목록이다. 없는 그룹이면 nullptr이다. 묶음을 내릴 때까지 유효하다.
		[[nodiscard]]
		static const RowVec* FindBySpawnGroupId(std::uint32_t spawnGroupId) noexcept
		{
			const auto* pTable = static_cast<const CSpawnGroupMonsterTable*>(GetCurrentTable());
			if (pTable == nullptr)
			{
				return nullptr;
			}
			const auto iter = pTable->m_rowsByGroup.find(spawnGroupId);
			return iter == pTable->m_rowsByGroup.end() ? nullptr : &iter->second;
		}

		// 모든 테이블을 읽은 뒤 그룹별 구성 목록을 만든다.
		[[nodiscard]]
		bool Init() override
		{
			m_rowsByGroup.clear();
			for (const auto& entry : GetRows())
			{
				m_rowsByGroup[entry.second.GetSpawnGroupId()].push_back(&entry.second);
			}
			return true;
		}

		// 구성 행은 있는 그룹과 몬스터를 가리키고 수가 1 이상이어야 한다. 한 그룹에 같은 몬스터 행은 하나만 둔다(Count로 합친다).
		// 구성이 없는 그룹도 거절한다. 어느 스포너도 쓰지 않는 그룹은 허용한다.
		[[nodiscard]]
		bool Validate() const override
		{
			for (const auto& entry : GetRows())
			{
				const auto& row = entry.second;
				if (CSpawnGroupTableBase::Find(row.GetSpawnGroupId()) == nullptr ||
					Monster::CMonsterTableBase::Find(row.GetMonsterId()) == nullptr || row.GetCount() == 0)
				{
					return false;
				}
			}
			for (const auto& group : m_rowsByGroup)
			{
				const auto& rows = group.second;
				for (std::size_t index = 0; index < rows.size(); ++index)
				{
					for (std::size_t other = index + 1; other < rows.size(); ++other)
					{
						if (rows[index]->GetMonsterId() == rows[other]->GetMonsterId())
						{
							return false;
						}
					}
				}
			}
			const auto* pGroups = CSpawnGroupTable::FindAllRows();
			if (pGroups == nullptr)
			{
				return false;
			}
			for (const auto& group : *pGroups)
			{
				if (!m_rowsByGroup.contains(group.first))
				{
					return false;
				}
			}
			return true;
		}

	private:
		std::unordered_map<std::uint32_t, RowVec> m_rowsByGroup;
	};
}
