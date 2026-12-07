#pragma once

namespace GameData::Server::Placement
{
	class CMapSpawnerPlacementTableBase : public IGameDataTable
	{
	public:
		[[nodiscard]]
		bool Load(const std::filesystem::path& path) final
		{
			static_assert(MapSpawnerPlacementFormat::kFormatVersion == CGameDataReader::kSupportedFormatVersion);
			const SGameDataFormat format
			{
				MapSpawnerPlacementFormat::kFormatVersion,
				MapSpawnerPlacementFormat::kTarget,
				MapSpawnerPlacementFormat::kTableName,
				MapSpawnerPlacementFormat::kSchemaHash,
			};
			m_lastReadResult = CGameDataReader::Read(path, format, &readRow, &SMapSpawnerPlacementRow::m_placementId, m_rows);
			return m_lastReadResult == EGameDataReadResult::Success;
		}

		[[nodiscard]]
		EGameDataReadResult GetLastReadResult() const noexcept
		{
			return m_lastReadResult;
		}

		// 현재 묶음에서 PK에 해당하는 읽기 전용 행을 찾는다.
		[[nodiscard]]
		static const SMapSpawnerPlacementRow* Find(std::uint32_t id);

	protected:
		[[nodiscard]]
		static const CMapSpawnerPlacementTableBase* GetCurrentTable() noexcept;
		[[nodiscard]]
		const auto& GetRows() const noexcept
		{
			return m_rows;
		}

	private:
		[[nodiscard]]
		static bool readRow(CGameDataReader& reader, SMapSpawnerPlacementRow& outRow)
		{
			if (!reader.ReadValue(outRow.m_placementId))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_spawnerId))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_radiusCm))
			{
				return false;
			}
			return true;
		}

	private:
		std::unordered_map<std::uint32_t, SMapSpawnerPlacementRow> m_rows;
		EGameDataReadResult m_lastReadResult = EGameDataReadResult::NotRead;
	};
}
