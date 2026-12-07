#pragma once

namespace GameData::Server::Placement
{
	class CMapPlacementTable final : public CMapPlacementTableBase
	{
	public:
		// PlacementId = MapId × kLocalIdRange + 레벨 안 번호(1..kLocalIdRange-1). UE 내보내기가 같은 식으로 만든다.
		static constexpr std::uint32_t kLocalIdRange = 100000;

		// 모든 테이블을 읽은 뒤 필요한 파생 데이터를 준비한다.
		[[nodiscard]]
		bool Init() override
		{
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
	};
}
