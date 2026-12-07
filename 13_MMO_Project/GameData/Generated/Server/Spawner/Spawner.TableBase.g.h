#pragma once

namespace GameData::Server::Spawner
{
	class CSpawnerTableBase : public IGameDataTable
	{
	public:
		[[nodiscard]]
		bool Load(const std::filesystem::path& path) final
		{
			static_assert(SpawnerFormat::kFormatVersion == CGameDataReader::kSupportedFormatVersion);
			const SGameDataFormat format
			{
				SpawnerFormat::kFormatVersion,
				SpawnerFormat::kTarget,
				SpawnerFormat::kTableName,
				SpawnerFormat::kSchemaHash,
			};
			m_lastReadResult = CGameDataReader::Read(path, format, &readRow, &SSpawnerRow::m_spawnerId, m_rows);
			return m_lastReadResult == EGameDataReadResult::Success;
		}

		[[nodiscard]]
		EGameDataReadResult GetLastReadResult() const noexcept
		{
			return m_lastReadResult;
		}

		// 현재 묶음에서 PK에 해당하는 읽기 전용 행을 찾는다.
		[[nodiscard]]
		static const SSpawnerRow* Find(std::uint32_t id);

	protected:
		[[nodiscard]]
		static const CSpawnerTableBase* GetCurrentTable() noexcept;
		[[nodiscard]]
		const auto& GetRows() const noexcept
		{
			return m_rows;
		}

	private:
		[[nodiscard]]
		static bool readRow(CGameDataReader& reader, SSpawnerRow& outRow)
		{
			if (!reader.ReadValue(outRow.m_spawnerId))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_respawnSeconds))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_spawnGroupId))
			{
				return false;
			}
			return true;
		}

	private:
		std::unordered_map<std::uint32_t, SSpawnerRow> m_rows;
		EGameDataReadResult m_lastReadResult = EGameDataReadResult::NotRead;
	};
}
