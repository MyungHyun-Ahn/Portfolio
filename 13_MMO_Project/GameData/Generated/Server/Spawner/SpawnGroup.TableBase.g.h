#pragma once

namespace GameData::Server::Spawner
{
	class CSpawnGroupTableBase : public IGameDataTable
	{
	public:
		[[nodiscard]]
		bool Load(const std::filesystem::path& path) final
		{
			static_assert(SpawnGroupFormat::kFormatVersion == CGameDataReader::kSupportedFormatVersion);
			const SGameDataFormat format
			{
				SpawnGroupFormat::kFormatVersion,
				SpawnGroupFormat::kTarget,
				SpawnGroupFormat::kTableName,
				SpawnGroupFormat::kSchemaHash,
			};
			m_lastReadResult = CGameDataReader::Read(path, format, &readRow, &SSpawnGroupRow::m_spawnGroupId, m_rows);
			return m_lastReadResult == EGameDataReadResult::Success;
		}

		[[nodiscard]]
		EGameDataReadResult GetLastReadResult() const noexcept
		{
			return m_lastReadResult;
		}

		// 현재 묶음에서 PK에 해당하는 읽기 전용 행을 찾는다.
		[[nodiscard]]
		static const SSpawnGroupRow* Find(std::uint32_t id);

	protected:
		[[nodiscard]]
		static const CSpawnGroupTableBase* GetCurrentTable() noexcept;
		[[nodiscard]]
		const auto& GetRows() const noexcept
		{
			return m_rows;
		}

	private:
		[[nodiscard]]
		static bool readRow(CGameDataReader& reader, SSpawnGroupRow& outRow)
		{
			if (!reader.ReadValue(outRow.m_spawnGroupId))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_description))
			{
				return false;
			}
			return true;
		}

	private:
		std::unordered_map<std::uint32_t, SSpawnGroupRow> m_rows;
		EGameDataReadResult m_lastReadResult = EGameDataReadResult::NotRead;
	};
}
