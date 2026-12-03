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
			return FindDefaultTownMapId().has_value() && FindWorldEntryTimeoutSeconds().has_value() && FindMoveToleranceCm().has_value();
		}

		[[nodiscard]]
		static std::optional<std::uint32_t> FindDefaultTownMapId()
		{
			const auto *pKey = Find(kDefaultTownMapKey);
			if (pKey == nullptr)
			{
				return std::nullopt;
			}
			const auto *pMap = World::CMapTableBase::Find(pKey->GetValue());
			if (pMap == nullptr || pMap->GetMapType() != MapType::Town)
			{
				return std::nullopt;
			}
			return pMap->GetMapId();
		}

		// 이동 승인 뒤 완료 요청을 기다리는 시간(초)이다. 이 시간이 지나면 맵이 연결을 끊는다.
		[[nodiscard]]
		static std::optional<std::uint32_t> FindWorldEntryTimeoutSeconds()
		{
			const auto *pKey = Find(kWorldEntryTimeoutKey);
			if (pKey == nullptr)
			{
				return std::nullopt;
			}
			return pKey->GetValue();
		}

		// 클라이언트가 보고한 좌표와 서버 좌표의 허용 거리(cm)다. 거리가 이 값보다 클 때만 NotiMoveSync로 보정한다.
		[[nodiscard]]
		static std::optional<std::uint32_t> FindMoveToleranceCm()
		{
			const auto *pKey = Find(kMoveToleranceKey);
			if (pKey == nullptr)
			{
				return std::nullopt;
			}
			return pKey->GetValue();
		}

	private:
		// GlobalKey의 항목 번호다. 실제 MapId는 Excel의 Value에서 읽는다.
		static constexpr std::uint32_t kDefaultTownMapKey = 1;
		static constexpr std::uint32_t kWorldEntryTimeoutKey = 2;
		static constexpr std::uint32_t kMoveToleranceKey = 3;
	};
}
