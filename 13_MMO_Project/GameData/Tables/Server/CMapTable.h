#pragma once

#include "../Common/NavMeshFile.h"

namespace GameData::Server::World
{
	struct SMapSectorLayout
	{
		std::int32_t m_minX{};
		std::int32_t m_minY{};
		std::int32_t m_maxX{};
		std::int32_t m_maxY{};
		std::uint32_t m_sectorSizeCm{};
		std::uint32_t m_columns{};
		std::uint32_t m_rows{};

		[[nodiscard]]
		static SMapSectorLayout FromRow(const SMapRow &row) noexcept
		{
			SMapSectorLayout layout{row.GetMinXCm(), row.GetMinYCm(), row.GetMaxXCm(), row.GetMaxYCm(), row.GetSectorSizeCm()};
			layout.m_columns = countCells(layout.m_minX, layout.m_maxX, layout.m_sectorSizeCm);
			layout.m_rows = countCells(layout.m_minY, layout.m_maxY, layout.m_sectorSizeCm);
			return layout;
		}

		[[nodiscard]]
		bool IsValid() const noexcept
		{
			const auto cells = static_cast<std::uint64_t>(m_columns) * m_rows;
			return cells > 0 && cells <= kMaxSectorCells;
		}

	private:
		[[nodiscard]]
		static std::uint32_t countCells(std::int32_t low, std::int32_t high, std::uint32_t size) noexcept
		{
			// Init은 Validate보다 먼저 실행된다. 잘못된 축은 0으로 남겨 검증에서 거절한다.
			if (size == 0 || high <= low)
			{
				return 0;
			}
			return static_cast<std::uint32_t>(1 + (static_cast<std::int64_t>(high) - low - 1) / size);
		}

	private:
		static constexpr std::uint32_t kMaxSectorCells = 4096;
	};

	class CMapTable final : public CMapTableBase
	{
	public:
		[[nodiscard]]
		static const SMapSectorLayout *FindSectorLayout(std::uint32_t mapId) noexcept
		{
			const auto *pTable = static_cast<const CMapTable *>(GetCurrentTable());
			if (pTable == nullptr)
			{
				return nullptr;
			}
			const auto &layouts = pTable->m_sectorLayouts;
			const auto iter = layouts.find(mapId);
			return iter == layouts.end() ? nullptr : &iter->second;
		}

		// 맵의 걸을 수 있는 땅이다. 없는 맵이면 nullptr이다. 묶음을 내릴 때까지 유효하고 바뀌지 않는다.
		[[nodiscard]]
		static const GameCoreLib::Navigation::CNavMesh *FindNavMesh(std::uint32_t mapId) noexcept
		{
			const auto *pTable = static_cast<const CMapTable *>(GetCurrentTable());
			if (pTable == nullptr)
			{
				return nullptr;
			}
			const auto iter = pTable->m_navMeshes.find(mapId);
			return iter == pTable->m_navMeshes.end() ? nullptr : &iter->second;
		}

		// 맵마다 섹터 배치를 계산하고 내비메시를 읽는다.
		[[nodiscard]]
		bool Init() override
		{
			m_sectorLayouts.clear();
			m_navMeshes.clear();
			for (const auto &[id, row] : GetRows())
			{
				m_sectorLayouts.emplace(id, SMapSectorLayout::FromRow(row));
				if (!LoadNavMesh(CGameDataReader::GetDataDirectory(), id, m_navMeshes[id]))
				{
					return false;
				}
			}
			return true;
		}

		// 모든 맵의 경계, 스폰 위치, 정원과 유휴 회수 시간을 확인한다. 스폰 위치는 걸을 수 있는 땅 위여야 하고, 부활할 맵은 마을이어야 한다.
		[[nodiscard]]
		bool Validate() const override
		{
			for (const auto& entry : GetRows())
			{
				const auto& row = entry.second;
				const auto layout = m_sectorLayouts.find(entry.first);
				if (layout == m_sectorLayouts.end() || !layout->second.IsValid() ||
					row.GetSpawnXCm() < row.GetMinXCm() || row.GetSpawnXCm() > row.GetMaxXCm() ||
					row.GetSpawnYCm() < row.GetMinYCm() || row.GetSpawnYCm() > row.GetMaxYCm() ||
					row.GetMaxUserCount() == 0 || row.GetIdleTimeoutSeconds() == 0)
				{
					return false;
				}
				if (!m_navMeshes.at(entry.first).IsWalkable({row.GetSpawnXCm(), row.GetSpawnYCm()}))
				{
					return false;
				}
				const auto respawnMap = GetRows().find(row.GetRespawnMapId());
				if (respawnMap == GetRows().end() || respawnMap->second.GetMapType() != MapType::Town)
				{
					return false;
				}
			}
			return true;
		}
	private:
		std::unordered_map<std::uint32_t, SMapSectorLayout> m_sectorLayouts;
		std::unordered_map<std::uint32_t, GameCoreLib::Navigation::CNavMesh> m_navMeshes;
	};
}
