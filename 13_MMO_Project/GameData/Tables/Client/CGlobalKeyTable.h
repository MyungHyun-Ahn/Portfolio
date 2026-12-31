#pragma once

namespace GameData::Client::Global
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
			// 클라이언트가 쓰는 값이 모두 있어야 한다.
			for (const std::uint32_t key : {kReviveDelayKey, kAutoReviveKey})
			{
				const auto *pRow = Find(key);
				if (pRow == nullptr || !pRow->GetClientValue())
				{
					return false;
				}
			}

			// 자동 부활이 부활 대기보다 빠르면 서버가 요청을 거절한다.
			return GetAutoReviveSeconds() >= GetReviveDelaySeconds();
		}

		// 아래 Get 함수들은 필요한 값이 있는지 Validate()가 확인한 뒤에만 부른다.
		// - 죽은 뒤 마을에서 부활할 수 있을 때까지 기다리는 시간(초)이다. 서버도 같은 값으로 확인한다.
		[[nodiscard]]
		static std::uint32_t GetReviveDelaySeconds()
		{
			return *Find(kReviveDelayKey)->GetClientValue();
		}

		// - 죽은 뒤 이 시간(초)이 될 때까지 부활하지 않으면 클라이언트가 마을 부활을 요청한다.
		[[nodiscard]]
		static std::uint32_t GetAutoReviveSeconds()
		{
			return *Find(kAutoReviveKey)->GetClientValue();
		}

	private:
		// GlobalKey의 항목 번호다. 값은 Excel의 ClientValue에 있다.
		static constexpr std::uint32_t kReviveDelayKey = 7;
		static constexpr std::uint32_t kAutoReviveKey = 8;
	};
}
