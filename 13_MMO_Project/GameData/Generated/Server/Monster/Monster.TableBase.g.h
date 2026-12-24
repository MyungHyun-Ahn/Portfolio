#pragma once

namespace GameData::Server::Monster
{
	class CMonsterTableBase : public IGameDataTable
	{
	public:
		[[nodiscard]]
		bool Load(const std::filesystem::path& path) final
		{
			static_assert(MonsterFormat::kFormatVersion == CGameDataReader::kSupportedFormatVersion);
			const SGameDataFormat format
			{
				MonsterFormat::kFormatVersion,
				MonsterFormat::kTarget,
				MonsterFormat::kTableName,
				MonsterFormat::kSchemaHash,
			};
			m_lastReadResult = CGameDataReader::Read(path, format, &readRow, &SMonsterRow::m_monsterId, m_rows);
			return m_lastReadResult == EGameDataReadResult::Success;
		}

		[[nodiscard]]
		EGameDataReadResult GetLastReadResult() const noexcept
		{
			return m_lastReadResult;
		}

		// 현재 묶음에서 PK에 해당하는 읽기 전용 행을 찾는다.
		[[nodiscard]]
		static const SMonsterRow* Find(std::uint32_t id);

	protected:
		[[nodiscard]]
		static const CMonsterTableBase* GetCurrentTable() noexcept;
		[[nodiscard]]
		const auto& GetRows() const noexcept
		{
			return m_rows;
		}

	private:
		[[nodiscard]]
		static bool readRow(CGameDataReader& reader, SMonsterRow& outRow)
		{
			if (!reader.ReadValue(outRow.m_monsterId))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_maxHp))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_attack))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_defense))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_hitRadiusCm))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_moveSpeedCmPerSec))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_detectRangeCm))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_chaseRangeCm))
			{
				return false;
			}
			return true;
		}

	private:
		std::unordered_map<std::uint32_t, SMonsterRow> m_rows;
		EGameDataReadResult m_lastReadResult = EGameDataReadResult::NotRead;
	};
}
