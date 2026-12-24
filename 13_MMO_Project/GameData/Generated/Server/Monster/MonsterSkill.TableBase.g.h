#pragma once

namespace GameData::Server::Monster
{
	class CMonsterSkillTableBase : public IGameDataTable
	{
	public:
		[[nodiscard]]
		bool Load(const std::filesystem::path& path) final
		{
			static_assert(MonsterSkillFormat::kFormatVersion == CGameDataReader::kSupportedFormatVersion);
			const SGameDataFormat format
			{
				MonsterSkillFormat::kFormatVersion,
				MonsterSkillFormat::kTarget,
				MonsterSkillFormat::kTableName,
				MonsterSkillFormat::kSchemaHash,
			};
			m_lastReadResult = CGameDataReader::Read(path, format, &readRow, &SMonsterSkillRow::m_monsterSkillId, m_rows);
			return m_lastReadResult == EGameDataReadResult::Success;
		}

		[[nodiscard]]
		EGameDataReadResult GetLastReadResult() const noexcept
		{
			return m_lastReadResult;
		}

		// 현재 묶음에서 PK에 해당하는 읽기 전용 행을 찾는다.
		[[nodiscard]]
		static const SMonsterSkillRow* Find(std::uint32_t id);

	protected:
		[[nodiscard]]
		static const CMonsterSkillTableBase* GetCurrentTable() noexcept;
		[[nodiscard]]
		const auto& GetRows() const noexcept
		{
			return m_rows;
		}

	private:
		[[nodiscard]]
		static bool readRow(CGameDataReader& reader, SMonsterSkillRow& outRow)
		{
			if (!reader.ReadValue(outRow.m_monsterSkillId))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_monsterId))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_skillId))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_weight))
			{
				return false;
			}
			return true;
		}

	private:
		std::unordered_map<std::uint32_t, SMonsterSkillRow> m_rows;
		EGameDataReadResult m_lastReadResult = EGameDataReadResult::NotRead;
	};
}
