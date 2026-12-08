#pragma once

namespace GameData::Server::Global
{
	class CGlobalKeyTable final : public CGlobalKeyTableBase
	{
	public:
		[[nodiscard]]
		bool Init() override
		{
			return true;
		}

		[[nodiscard]]
		bool Validate() const override
		{
			// 기본 마을은 Map 표에 있는 마을이어야 한다.
			const auto *pTownKey = Find(kDefaultTownMapKey);
			if (pTownKey == nullptr)
			{
				return false;
			}
			const auto *pMap = World::CMapTableBase::Find(pTownKey->GetValue());
			if (pMap == nullptr || pMap->GetMapType() != MapType::Town)
			{
				return false;
			}

			return Find(kWorldEntryTimeoutKey) != nullptr;
		}

		// 아래 Get 함수들은 Validate()를 통과한 뒤에만 부른다. 항목이 없으면 서버가 시작하지 않으므로 없는 경우를 다루지 않는다.
		// - 저장한 맵이 없는 캐릭터가 처음 들어가는 마을의 MapId다.
		[[nodiscard]]
		static std::uint32_t GetDefaultTownMapId()
		{
			return Find(kDefaultTownMapKey)->GetValue();
		}

		// - 이동 승인 뒤 완료 요청을 기다리는 시간(초)이다. 이 시간이 지나면 맵이 연결을 끊는다.
		[[nodiscard]]
		static std::uint32_t GetWorldEntryTimeoutSeconds()
		{
			return Find(kWorldEntryTimeoutKey)->GetValue();
		}

	private:
		// GlobalKey의 항목 번호다. 실제 MapId는 Excel의 Value에서 읽는다.
		static constexpr std::uint32_t kDefaultTownMapKey = 1;
		static constexpr std::uint32_t kWorldEntryTimeoutKey = 2;
	};
}
