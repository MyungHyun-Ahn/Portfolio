#pragma once

namespace GameData::Server::Spawner
{
	class CSpawnGroupTable final : public CSpawnGroupTableBase
	{
	public:
		// 현재 묶음의 모든 그룹 행이다. 뒤에 포함되는 CSpawnGroupMonsterTable이 구성 없는 그룹을 찾을 때 쓴다.
		[[nodiscard]]
		static const std::unordered_map<std::uint32_t, SSpawnGroupRow>* FindAllRows() noexcept
		{
			const auto* pTable = static_cast<const CSpawnGroupTable*>(GetCurrentTable());
			return pTable == nullptr ? nullptr : &pTable->GetRows();
		}

		// 모든 테이블을 읽은 뒤 필요한 파생 데이터를 준비한다.
		[[nodiscard]]
		bool Init() override
		{
			return true;
		}

		// 그룹 자체에는 확인할 규칙이 없다. 구성 검사는 CSpawnGroupMonsterTable이 한다.
		[[nodiscard]]
		bool Validate() const override
		{
			return true;
		}
	};
}
