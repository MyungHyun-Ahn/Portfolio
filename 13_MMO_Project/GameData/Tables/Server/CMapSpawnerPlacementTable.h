#pragma once

namespace GameData::Server::Placement
{
	class CMapSpawnerPlacementTable final : public CMapSpawnerPlacementTableBase
	{
	public:
		// 스폰 반경이 시야를 벗어나는 첫 배치의 PlacementId를 반환한다. 모두 맞으면 0이다. 게임 데이터를 읽은 뒤에 부른다.
		// 반경 0은 항상 허용한다. 양수면 sectorViewRadius × 그 맵의 SectorSizeCm 미만이어야 한다.
		// 스포너는 중심 섹터 하나로 활성을 판정하므로, 원 안에 선 플레이어가 항상 중심 섹터를 시야에 두게 하는 조건이다.
		// 시야 섹터 수가 서버 설정이라 Validate()에서 볼 수 없어 서버 시작 단계가 한 번 부른다.
		[[nodiscard]]
		static std::uint32_t FindRadiusOutOfView(std::uint32_t sectorViewRadius) noexcept
		{
			const auto* pTable = static_cast<const CMapSpawnerPlacementTable*>(GetCurrentTable());
			for (const auto& entry : pTable->GetRows())
			{
				const auto& row = entry.second;
				if (row.GetRadiusCm() == 0)
				{
					continue;
				}
				const auto* pMap = World::CMapTableBase::Find(CMapPlacementTableBase::Find(row.GetPlacementId())->GetMapId());
				if (row.GetRadiusCm() >= static_cast<std::uint64_t>(sectorViewRadius) * pMap->GetSectorSizeCm())
				{
					return row.GetPlacementId();
				}
			}
			return 0;
		}

		// 모든 테이블을 읽은 뒤 필요한 파생 데이터를 준비한다.
		[[nodiscard]]
		bool Init() override
		{
			return true;
		}

		// 확장 행은 종류가 Spawner인 공통 배치 행과 있는 스포너 종류를 가리켜야 한다.
		// 스폰 범위(중심 ± 반경)는 맵 경계 안에 들어가야 한다. 스포너는 뽑은 좌표를 경계로 자르지 않는다.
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
			}
			return true;
		}
	};
}
