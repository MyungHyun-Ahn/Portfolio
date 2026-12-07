#pragma once

namespace GameData::Server::Placement
{
	class CMapPlacementTableBase : public IGameDataTable
	{
	public:
		[[nodiscard]]
		bool Load(const std::filesystem::path& path) final
		{
			static_assert(MapPlacementFormat::kFormatVersion == CGameDataReader::kSupportedFormatVersion);
			const SGameDataFormat format
			{
				MapPlacementFormat::kFormatVersion,
				MapPlacementFormat::kTarget,
				MapPlacementFormat::kTableName,
				MapPlacementFormat::kSchemaHash,
			};
			m_lastReadResult = CGameDataReader::Read(path, format, &readRow, &SMapPlacementRow::m_placementId, m_rows);
			return m_lastReadResult == EGameDataReadResult::Success;
		}

		[[nodiscard]]
		EGameDataReadResult GetLastReadResult() const noexcept
		{
			return m_lastReadResult;
		}

		// 현재 묶음에서 PK에 해당하는 읽기 전용 행을 찾는다.
		[[nodiscard]]
		static const SMapPlacementRow* Find(std::uint32_t id);

	protected:
		[[nodiscard]]
		static const CMapPlacementTableBase* GetCurrentTable() noexcept;
		[[nodiscard]]
		const auto& GetRows() const noexcept
		{
			return m_rows;
		}

	private:
		[[nodiscard]]
		static bool readRow(CGameDataReader& reader, SMapPlacementRow& outRow)
		{
			if (!reader.ReadValue(outRow.m_placementId))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_mapId))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_placementType))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_xCm))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_yCm))
			{
				return false;
			}
			return true;
		}

	private:
		std::unordered_map<std::uint32_t, SMapPlacementRow> m_rows;
		EGameDataReadResult m_lastReadResult = EGameDataReadResult::NotRead;
	};
}
