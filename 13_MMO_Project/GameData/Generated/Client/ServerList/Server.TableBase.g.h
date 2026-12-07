#pragma once

namespace GameData::Client::ServerList
{
	class CServerTableBase : public IGameDataTable
	{
	public:
		[[nodiscard]]
		bool Load(const std::filesystem::path& path) final
		{
			static_assert(ServerFormat::kFormatVersion == CGameDataReader::kSupportedFormatVersion);
			const SGameDataFormat format
			{
				ServerFormat::kFormatVersion,
				ServerFormat::kTarget,
				ServerFormat::kTableName,
				ServerFormat::kSchemaHash,
			};
			m_lastReadResult = CGameDataReader::Read(path, format, &readRow, &SServerRow::m_serverId, m_rows);
			return m_lastReadResult == EGameDataReadResult::Success;
		}

		[[nodiscard]]
		EGameDataReadResult GetLastReadResult() const noexcept
		{
			return m_lastReadResult;
		}

		// 현재 묶음에서 PK에 해당하는 읽기 전용 행을 찾는다.
		[[nodiscard]]
		static const SServerRow* Find(std::uint32_t id);

	protected:
		[[nodiscard]]
		static const CServerTableBase* GetCurrentTable() noexcept;
		[[nodiscard]]
		const auto& GetRows() const noexcept
		{
			return m_rows;
		}

	private:
		[[nodiscard]]
		static bool readRow(CGameDataReader& reader, SServerRow& outRow)
		{
			if (!reader.ReadValue(outRow.m_serverId))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_nameStringId))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_ip))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_port))
			{
				return false;
			}
			return true;
		}

	private:
		std::unordered_map<std::uint32_t, SServerRow> m_rows;
		EGameDataReadResult m_lastReadResult = EGameDataReadResult::NotRead;
	};
}
