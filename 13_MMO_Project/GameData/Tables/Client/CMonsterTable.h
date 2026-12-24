#pragma once

namespace GameData::Client::Monster
{
	class CMonsterTable final : public CMonsterTableBase
	{
	public:
		// 모든 테이블을 읽은 뒤 필요한 파생 데이터를 준비한다.
		[[nodiscard]]
		bool Init() override
		{
			return true;
		}

		// 표시 이름의 문자열 키가 있는 행을 가리키고, 표시 크기는 1% 이상이고, 몸 반지름과 이동 속도는 1 이상이며, 메시 경로를 적었다면 프로젝트 패키지 경로(/Game/...)인지 확인한다.
		// 그 에셋이 실제로 있는지는 여기서 알 수 없다. 없으면 클라이언트가 임시 메시로 표시한다.
		[[nodiscard]]
		bool Validate() const override
		{
			for (const auto& entry : GetRows())
			{
				const auto& row = entry.second;
				if (Localization::CStringTableBase::Find(row.GetNameStringId()) == nullptr || row.GetScalePercent() == 0 ||
					row.GetHitRadiusCm() == 0 || row.GetMoveSpeedCmPerSec() == 0)
				{
					return false;
				}
				const auto& meshPath = row.GetMeshAssetPath();
				if (meshPath.has_value() && (!meshPath->starts_with("/Game/") || meshPath->back() == '/'))
				{
					return false;
				}
			}
			return true;
		}
	};
}
