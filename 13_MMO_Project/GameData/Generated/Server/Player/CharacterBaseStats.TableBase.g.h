#pragma once

namespace GameData::Server::Player
{
	class CCharacterBaseStatsTableBase : public IGameDataTable
	{
	public:
		[[nodiscard]]
		bool Load(const std::filesystem::path& path) final
		{
			static_assert(CharacterBaseStatsFormat::kFormatVersion == CGameDataReader::kSupportedFormatVersion);
			const SGameDataFormat format
			{
				CharacterBaseStatsFormat::kFormatVersion,
				CharacterBaseStatsFormat::kTarget,
				CharacterBaseStatsFormat::kTableName,
				CharacterBaseStatsFormat::kSchemaHash,
			};
			m_lastReadResult = CGameDataReader::Read(path, format, &readRow, &SCharacterBaseStatsRow::m_characterBaseStatsId, m_rows);
			return m_lastReadResult == EGameDataReadResult::Success;
		}

		[[nodiscard]]
		EGameDataReadResult GetLastReadResult() const noexcept
		{
			return m_lastReadResult;
		}

		// 현재 묶음에서 PK에 해당하는 읽기 전용 행을 찾는다.
		[[nodiscard]]
		static const SCharacterBaseStatsRow* Find(std::uint32_t id);

	protected:
		[[nodiscard]]
		static const CCharacterBaseStatsTableBase* GetCurrentTable() noexcept;
		[[nodiscard]]
		const auto& GetRows() const noexcept
		{
			return m_rows;
		}

	private:
		[[nodiscard]]
		static bool readRow(CGameDataReader& reader, SCharacterBaseStatsRow& outRow)
		{
			if (!reader.ReadValue(outRow.m_characterBaseStatsId))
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
			if (!reader.ReadValue(outRow.m_moveSpeedCmPerSecond))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_bodyRadiusCm))
			{
				return false;
			}
			return true;
		}

	private:
		std::unordered_map<std::uint32_t, SCharacterBaseStatsRow> m_rows;
		EGameDataReadResult m_lastReadResult = EGameDataReadResult::NotRead;
	};
}
