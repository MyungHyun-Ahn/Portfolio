#pragma once

namespace GameData::Server::Placement
{
	class CMapSpawnerPlacementTable final : public CMapSpawnerPlacementTableBase
	{
	public:
		// 모든 테이블을 읽은 뒤 필요한 파생 데이터를 준비한다.
		[[nodiscard]]
		bool Init() override
		{
			return true;
		}

		// 확장 행은 종류가 Spawner인 공통 배치 행과 있는 스포너 종류를 가리켜야 한다.
		// 스폰 범위(중심 ± 반경)는 맵 경계 안에 들어가야 한다. 스포너는 뽑은 좌표를 경계로 자르지 않는다.
		// 중심은 걸을 수 있는 땅 위여야 한다. 스포너는 땅 위의 점이 나올 때까지 다시 뽑으므로, 범위 안에 땅이 있어야 끝난다.
		[[nodiscard]]
		bool Validate() const override
		{
			for (const auto& entry : GetRows())
			{
				const auto& row = entry.second;
				const auto* pPlacement = CMapPlacementTableBase::Find(row.GetPlacementId());
				if (pPlacement == nullptr || pPlacement->GetPlacementType() != PlacementType::Spawner ||
					Spawner::CSpawnerTableBase::Find(row.GetSpawnerId()) == nullptr)
				{
					return false;
				}
				const auto* pMap = World::CMapTableBase::Find(pPlacement->GetMapId());
				const auto radius = static_cast<std::int64_t>(row.GetRadiusCm());
				if (pMap == nullptr ||
					pPlacement->GetXCm() - radius < pMap->GetMinXCm() || pPlacement->GetXCm() + radius > pMap->GetMaxXCm() ||
					pPlacement->GetYCm() - radius < pMap->GetMinYCm() || pPlacement->GetYCm() + radius > pMap->GetMaxYCm())
				{
					return false;
				}
				if (!World::CMapTable::FindNavMesh(pPlacement->GetMapId())->IsWalkable({pPlacement->GetXCm(), pPlacement->GetYCm()}))
				{
					return false;
				}
			}
			return true;
		}
	};
}
