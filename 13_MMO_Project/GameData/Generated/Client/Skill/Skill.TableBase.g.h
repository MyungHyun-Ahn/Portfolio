#pragma once

namespace GameData::Client::Skill
{
	class CSkillTableBase : public IGameDataTable
	{
	public:
		[[nodiscard]]
		bool Load(const std::filesystem::path& path) final
		{
			static_assert(SkillFormat::kFormatVersion == CGameDataReader::kSupportedFormatVersion);
			const SGameDataFormat format
			{
				SkillFormat::kFormatVersion,
				SkillFormat::kTarget,
				SkillFormat::kTableName,
				SkillFormat::kSchemaHash,
			};
			m_lastReadResult = CGameDataReader::Read(path, format, &readRow, &SSkillRow::m_skillId, m_rows);
			return m_lastReadResult == EGameDataReadResult::Success;
		}

		[[nodiscard]]
		EGameDataReadResult GetLastReadResult() const noexcept
		{
			return m_lastReadResult;
		}

		// 현재 묶음에서 PK에 해당하는 읽기 전용 행을 찾는다.
		[[nodiscard]]
		static const SSkillRow* Find(std::uint32_t id);

	protected:
		[[nodiscard]]
		static const CSkillTableBase* GetCurrentTable() noexcept;
		[[nodiscard]]
		const auto& GetRows() const noexcept
		{
			return m_rows;
		}

	private:
		[[nodiscard]]
		static bool readRow(CGameDataReader& reader, SSkillRow& outRow)
		{
			if (!reader.ReadValue(outRow.m_skillId))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_nameStringId))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_targeting))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_castRangeCm))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_areaShape))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_areaAnchor))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_areaRadiusCm))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_areaAngleDeg))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_areaWidthCm))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_areaLengthCm))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_maxTargetCount))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_cooldownMs))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_castTimeMs))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_moveLockMs))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_skillObjectType))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_durationMs))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_tickIntervalMs))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_projectileSpeedCmPerSec))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_projectileRadiusCm))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_projectileRangeCm))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_castEffectId))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_activateEffectId))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_objectEffectId))
			{
				return false;
			}
			if (!reader.ReadValue(outRow.m_objectMaterialAssetPath))
			{
				return false;
			}
			return true;
		}

	private:
		std::unordered_map<std::uint32_t, SSkillRow> m_rows;
		EGameDataReadResult m_lastReadResult = EGameDataReadResult::NotRead;
	};
}
