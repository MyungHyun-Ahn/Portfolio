#pragma once

namespace GameData::Server::World
{
	class CMapTableBase : public IGameDataTable
	{
	public:
		[[nodiscard]]
		bool Load(const std::filesystem::path& path) final
		{
			static_assert(MapFormat::kFormatVersion == CGameDataReader::kSupportedFormatVersion);
			const SGameDataFormat format
			{
				MapFormat::kFormatVersion,
				MapFormat::kTarget,
				MapFormat::kTableName,
				MapFormat::kSchemaHash,
			};
			m_lastReadResult = CGameDataReader::Read(path, format, &readRow, &SMapRow::m_mapId, m_rows);
			return m_lastReadResult == EGameDataReadResult::Success;
		}

		[[nodiscard]]
		EGameDataReadResult GetLastReadResult() const noexcept
		{
			return m_lastReadResult;
		}

		// 현재 묶음에서 PK에 해당하는 읽기 전용 행을 찾는다.
		[[nodiscard]]
		static const SMapRow* Find(std::uint32_t id);

	protected:
		[[nodiscard]]
		static const CMapTableBase* GetCurrentTable() noexcept;
		[[nodiscard]]
		const auto& GetRows() const noexcept
		{
			return m_rows;
		}

	private:
		[[nodiscard]]
		static bool readRow(CGameDataReader& reader, SMapRow& outRow)
		{
			if (!reader.ReadValue(outRow.m_mapId))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_mapType))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_minXCm))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_minYCm))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_maxXCm))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_maxYCm))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_spawnXCm))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_spawnYCm))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_maxUserCount))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_idleTimeoutSeconds))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_sectorSizeCm))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_respawnMapId))
			{
				return false;
			}
			return true;
		}

	private:
		std::unordered_map<std::uint32_t, SMapRow> m_rows;
		EGameDataReadResult m_lastReadResult = EGameDataReadResult::NotRead;
	};
}
