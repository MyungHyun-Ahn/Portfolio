#pragma once

namespace GameData::Server::Spawner
{
	class CSpawnerTable final : public CSpawnerTableBase
	{
	public:
		// 모든 테이블을 읽은 뒤 필요한 파생 데이터를 준비한다.
		[[nodiscard]]
		bool Init() override
		{
			return true;
		}

		// 리스폰 시간은 1초 이상이고, 소환할 그룹이 있어야 한다.
		[[nodiscard]]
		bool Validate() const override
		{
			for (const auto& entry : GetRows())
			{
				const auto& row = entry.second;
				if (row.GetRespawnSeconds() == 0 || CSpawnGroupTableBase::Find(row.GetSpawnGroupId()) == nullptr)
				{
					return false;
				}
			}
			return true;
		}
	};
}
