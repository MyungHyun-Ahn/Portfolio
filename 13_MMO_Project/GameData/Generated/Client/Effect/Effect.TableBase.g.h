#pragma once

namespace GameData::Client::Effect
{
	class CEffectTableBase : public IGameDataTable
	{
	public:
		[[nodiscard]]
		bool Load(const std::filesystem::path& path) final
		{
			static_assert(EffectFormat::kFormatVersion == CGameDataReader::kSupportedFormatVersion);
			const SGameDataFormat format
			{
				EffectFormat::kFormatVersion,
				EffectFormat::kTarget,
				EffectFormat::kTableName,
				EffectFormat::kSchemaHash,
			};
			m_lastReadResult = CGameDataReader::Read(path, format, &readRow, &SEffectRow::m_effectId, m_rows);
			return m_lastReadResult == EGameDataReadResult::Success;
		}

		[[nodiscard]]
		EGameDataReadResult GetLastReadResult() const noexcept
		{
			return m_lastReadResult;
		}

		// 현재 묶음에서 PK에 해당하는 읽기 전용 행을 찾는다.
		[[nodiscard]]
		static const SEffectRow* Find(std::uint32_t id);

	protected:
		[[nodiscard]]
		static const CEffectTableBase* GetCurrentTable() noexcept;
		[[nodiscard]]
		const auto& GetRows() const noexcept
		{
			return m_rows;
		}

	private:
		[[nodiscard]]
		static bool readRow(CGameDataReader& reader, SEffectRow& outRow)
		{
			if (!reader.ReadValue(outRow.m_effectId))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_assetPath))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_offsetZCm))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_scaleX))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_scaleY))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_scaleZ))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_playbackRate))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_displayMs))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_artRadiusCm))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_artLengthCm))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_artWidthCm))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_beamEndParam))
			{
				return false;
			}
			return true;
		}

	private:
		std::unordered_map<std::uint32_t, SEffectRow> m_rows;
		EGameDataReadResult m_lastReadResult = EGameDataReadResult::NotRead;
	};
}
