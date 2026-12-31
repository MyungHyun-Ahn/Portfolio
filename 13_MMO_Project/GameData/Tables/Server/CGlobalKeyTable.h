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
			// 서버가 쓰는 값이 모두 있어야 한다.
			for (const std::uint32_t key : {kDefaultTownMapKey, kWorldEntryTimeoutKey, kMonsterActionIntervalKey,
				kMaxMonsterActionsPerFrameKey, kMonsterApproachPercentKey, kMonsterHuntingAreaPercentKey, kReviveDelayKey})
			{
				const auto *pRow = Find(key);
				if (pRow == nullptr || !pRow->GetServerValue())
				{
					return false;
				}
			}

			// 기본 마을은 Map 표에 있는 마을이어야 한다.
			const auto *pMap = World::CMapTableBase::Find(GetDefaultTownMapId());
			if (pMap == nullptr || pMap->GetMapType() != MapType::Town)
			{
				return false;
			}

			// 다가가는 거리가 100 %를 넘으면 스킬이 닿지 않는 곳에 서서 공격하지 못한다.
			if (GetMonsterApproachPercent() > 100)
			{
				return false;
			}

			// 사냥 영역이 추적 한계보다 크면 쫓기 시작하자마자 돌아가야 하는 플레이어를 고른다.
			return GetMonsterHuntingAreaPercent() <= 100;
		}

		// 아래 Get 함수들은 필요한 값이 있는지 Validate()가 확인한 뒤에만 부른다. 없으면 서버가 시작하지 않으므로 없는 경우를 다루지 않는다.
		// - 저장한 맵이 없는 캐릭터가 처음 들어가는 마을의 MapId다.
		[[nodiscard]]
		static std::uint32_t GetDefaultTownMapId()
		{
			return *Find(kDefaultTownMapKey)->GetServerValue();
		}

		// - 이동 승인 뒤 완료 요청을 기다리는 시간(초)이다. 이 시간이 지나면 맵이 연결을 끊는다.
		[[nodiscard]]
		static std::uint32_t GetWorldEntryTimeoutSeconds()
		{
			return *Find(kWorldEntryTimeoutKey)->GetServerValue();
		}

		// - 몬스터의 행동 간격(ms)이다. 몬스터 하나는 무거운 일(플레이어 찾기, 길 찾기)을 한 뒤 이 간격이 지나야 다시 한다.
		//   새 대상에게 가는 첫 길과, 길 끝에서 대상이 멀어져 이어 가는 길은 기다리지 않는다.
		[[nodiscard]]
		static std::uint32_t GetMonsterActionIntervalMs()
		{
			return *Find(kMonsterActionIntervalKey)->GetServerValue();
		}

		// - 맵 하나에서 한 프레임에 행동할 수 있는 몬스터 수다. 걷기와 거리 확인처럼 가벼운 일은 세지 않는다.
		[[nodiscard]]
		static std::uint32_t GetMaxMonsterActionsPerFrame()
		{
			return *Find(kMaxMonsterActionsPerFrameKey)->GetServerValue();
		}

		// - 몬스터가 스킬을 쓰려고 다가가는 거리다. 스킬이 닿는 거리의 백분율이다(1~100).
		[[nodiscard]]
		static std::uint32_t GetMonsterApproachPercent()
		{
			return *Find(kMonsterApproachPercentKey)->GetServerValue();
		}

		// - 몬스터의 사냥 영역의 반지름이다. 추적 한계(Monster 표의 ChaseRangeCm)의 백분율이다(1~100).
		[[nodiscard]]
		static std::uint32_t GetMonsterHuntingAreaPercent()
		{
			return *Find(kMonsterHuntingAreaPercentKey)->GetServerValue();
		}

		// - 죽은 뒤 마을에서 부활할 수 있을 때까지 기다리는 시간(초)이다.
		[[nodiscard]]
		static std::uint32_t GetReviveDelaySeconds()
		{
			return *Find(kReviveDelayKey)->GetServerValue();
		}

	private:
		// GlobalKey의 항목 번호다. 값은 Excel의 ServerValue에 있다.
		static constexpr std::uint32_t kDefaultTownMapKey = 1;
		static constexpr std::uint32_t kWorldEntryTimeoutKey = 2;
		static constexpr std::uint32_t kMonsterActionIntervalKey = 3;
		static constexpr std::uint32_t kMaxMonsterActionsPerFrameKey = 4;
		static constexpr std::uint32_t kMonsterApproachPercentKey = 5;
		static constexpr std::uint32_t kMonsterHuntingAreaPercentKey = 6;
		static constexpr std::uint32_t kReviveDelayKey = 7;
	};
}
