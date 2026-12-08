#pragma once

namespace GameData::Server::GameCheck
{
	class CGameCheckKeyTableBase : public IGameDataTable
	{
	public:
		[[nodiscard]]
		bool Load(const std::filesystem::path& path) final
		{
			static_assert(GameCheckKeyFormat::kFormatVersion == CGameDataReader::kSupportedFormatVersion);
			const SGameDataFormat format
			{
				GameCheckKeyFormat::kFormatVersion,
				GameCheckKeyFormat::kTarget,
				GameCheckKeyFormat::kTableName,
				GameCheckKeyFormat::kSchemaHash,
			};
			m_lastReadResult = CGameDataReader::Read(path, format, &readRow, &SGameCheckKeyRow::m_keyId, m_rows);
			return m_lastReadResult == EGameDataReadResult::Success;
		}

		[[nodiscard]]
		EGameDataReadResult GetLastReadResult() const noexcept
		{
			return m_lastReadResult;
		}

		// 현재 묶음에서 PK에 해당하는 읽기 전용 행을 찾는다.
		[[nodiscard]]
		static const SGameCheckKeyRow* Find(std::uint32_t id);

	protected:
		[[nodiscard]]
		static const CGameCheckKeyTableBase* GetCurrentTable() noexcept;
		[[nodiscard]]
		const auto& GetRows() const noexcept
		{
			return m_rows;
		}

	private:
		[[nodiscard]]
		static bool readRow(CGameDataReader& reader, SGameCheckKeyRow& outRow)
		{
			if (!reader.ReadValue(outRow.m_keyId))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_value))
			{
				return false;
			}
			return true;
		}

	private:
		std::unordered_map<std::uint32_t, SGameCheckKeyRow> m_rows;
		EGameDataReadResult m_lastReadResult = EGameDataReadResult::NotRead;
	};
}
