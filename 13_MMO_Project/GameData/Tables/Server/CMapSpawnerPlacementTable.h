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
			}
			return true;
		}
	};
}
