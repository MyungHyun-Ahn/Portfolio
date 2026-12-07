#pragma once

namespace GameData::Client::Localization
{
	class CStringTableBase : public IGameDataTable
	{
	public:
		[[nodiscard]]
		bool Load(const std::filesystem::path& path) final
		{
			static_assert(StringFormat::kFormatVersion == CGameDataReader::kSupportedFormatVersion);
			const SGameDataFormat format
			{
				StringFormat::kFormatVersion,
				StringFormat::kTarget,
				StringFormat::kTableName,
				StringFormat::kSchemaHash,
			};
			m_lastReadResult = CGameDataReader::Read(path, format, &readRow, &SStringRow::m_stringId, m_rows);
			return m_lastReadResult == EGameDataReadResult::Success;
		}

		[[nodiscard]]
		EGameDataReadResult GetLastReadResult() const noexcept
		{
			return m_lastReadResult;
		}

		// 현재 묶음에서 PK에 해당하는 읽기 전용 행을 찾는다.
		[[nodiscard]]
		static const SStringRow* Find(std::uint32_t id);

	protected:
		[[nodiscard]]
		static const CStringTableBase* GetCurrentTable() noexcept;
		[[nodiscard]]
		const auto& GetRows() const noexcept
		{
			return m_rows;
		}

	private:
		[[nodiscard]]
		static bool readRow(CGameDataReader& reader, SStringRow& outRow)
		{
			if (!reader.ReadValue(outRow.m_stringId))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_ko))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_en))
			{
				return false;
			}
			return true;
		}

	private:
		std::unordered_map<std::uint32_t, SStringRow> m_rows;
		EGameDataReadResult m_lastReadResult = EGameDataReadResult::NotRead;
	};
}
