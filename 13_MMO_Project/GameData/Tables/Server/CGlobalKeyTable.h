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
			return FindDefaultTownMapId().has_value();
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

	private:
		// GlobalKey의 항목 번호다. 실제 MapId는 Excel의 Value에서 읽는다.
		static constexpr std::uint32_t kDefaultTownMapKey = 1;
	};
}
