#pragma once

namespace GameData::Server::Placement
{
	class CMapPlacementTable final : public CMapPlacementTableBase
	{
	public:
		// PlacementId = MapId × kLocalIdRange + 레벨 안 번호(1..kLocalIdRange-1). UE 내보내기가 같은 식으로 만든다.
		static constexpr std::uint32_t kLocalIdRange = 100000;

		using RowVec = std::vector<const SMapPlacementRow*>;

		// 맵에 놓인 배치 행 목록이다(PlacementId 오름차순). 배치가 없는 맵이면 nullptr이다. 묶음을 내릴 때까지 유효하다.
		[[nodiscard]]
		static const RowVec* FindByMapId(std::uint32_t mapId) noexcept
		{
			const auto* pTable = static_cast<const CMapPlacementTable*>(GetCurrentTable());
			if (pTable == nullptr)
			{
				return nullptr;
			}
			const auto iter = pTable->m_rowsByMap.find(mapId);
			return iter == pTable->m_rowsByMap.end() ? nullptr : &iter->second;
		}

		// 모든 테이블을 읽은 뒤 맵별 배치 목록을 만든다.
		[[nodiscard]]
		bool Init() override
		{
			m_rowsByMap.clear();
			for (const auto& entry : GetRows())
			{
				m_rowsByMap[entry.second.GetMapId()].push_back(&entry.second);
			}
			for (auto& entry : m_rowsByMap)
			{
				std::sort(entry.second.begin(), entry.second.end(), [](const SMapPlacementRow* pLeft, const SMapPlacementRow* pRight)
				{
					return pLeft->GetPlacementId() < pRight->GetPlacementId();
				});
			}
			return true;
		}

		// 배치는 있는 맵의 경계 안에 있고, ID가 그 맵의 번호 범위에 속해야 한다. 스포너 배치는 확장 행이 있어야 한다.
		// 스폰 반경은 서버 설정(시야 섹터 수)이 필요해서 여기서 보지 않고 서버 시작 단계에서 확인한다.
		[[nodiscard]]
		bool Validate() const override
		{
			for (const auto& entry : GetRows())
			{
				const auto& row = entry.second;
				const auto* pMap = World::CMapTableBase::Find(row.GetMapId());
				if (pMap == nullptr || row.GetPlacementId() / kLocalIdRange != row.GetMapId() || row.GetPlacementId() % kLocalIdRange == 0 ||
					row.GetXCm() < pMap->GetMinXCm() || row.GetXCm() > pMap->GetMaxXCm() ||
					row.GetYCm() < pMap->GetMinYCm() || row.GetYCm() > pMap->GetMaxYCm())
				{
					return false;
				}
				if (row.GetPlacementType() == PlacementType::Spawner && CMapSpawnerPlacementTableBase::Find(row.GetPlacementId()) == nullptr)
				{
					return false;
				}
			}
			return true;
		}

	private:
		std::unordered_map<std::uint32_t, RowVec> m_rowsByMap;
	};
}
