#pragma once

namespace GameData::Server::GameCheck
{
	// 서버가 클라이언트의 요청을 검증할 때 쓰는 값(허용 오차 등)을 모은 표다.
	class CGameCheckKeyTable final : public CGameCheckKeyTableBase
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
			return FindMoveToleranceCm().has_value();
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
		// GameCheckKey의 항목 번호다. 값은 Excel의 Value에서 읽는다.
		static constexpr std::uint32_t kMoveToleranceKey = 1;
	};
}
