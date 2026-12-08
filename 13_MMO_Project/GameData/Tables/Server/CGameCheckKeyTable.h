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
			return FindMoveToleranceCm().has_value() && FindSkillRangeToleranceCm().has_value() &&
				FindSkillCooldownToleranceMs().has_value() && FindSkillMoveLockToleranceMs().has_value();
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

		// 스킬의 사거리와 범위를 검사할 때 대상의 몸 반지름에 더하는 거리(cm)다. 클라이언트와 서버의 좌표 차이를 봐준다.
		[[nodiscard]]
		static std::optional<std::uint32_t> FindSkillRangeToleranceCm()
		{
			const auto *pKey = Find(kSkillRangeToleranceKey);
			if (pKey == nullptr)
			{
				return std::nullopt;
			}
			return pKey->GetValue();
		}

		// 재사용 대기가 이 시간(ms) 이하로 남은 요청은 받아들인다. 클라이언트와 서버의 시각 차이를 봐준다.
		[[nodiscard]]
		static std::optional<std::uint32_t> FindSkillCooldownToleranceMs()
		{
			const auto *pKey = Find(kSkillCooldownToleranceKey);
			if (pKey == nullptr)
			{
				return std::nullopt;
			}
			return pKey->GetValue();
		}

		// 스킬의 이동 잠금이 이 시간(ms) 이하로 남은 이동 요청은 받아들인다. 클라이언트와 서버의 시각 차이를 봐준다.
		[[nodiscard]]
		static std::optional<std::uint32_t> FindSkillMoveLockToleranceMs()
		{
			const auto *pKey = Find(kSkillMoveLockToleranceKey);
			if (pKey == nullptr)
			{
				return std::nullopt;
			}
			return pKey->GetValue();
		}

	private:
		// GameCheckKey의 항목 번호다. 값은 Excel의 Value에서 읽는다.
		static constexpr std::uint32_t kMoveToleranceKey = 1;
		static constexpr std::uint32_t kSkillRangeToleranceKey = 2;
		static constexpr std::uint32_t kSkillCooldownToleranceKey = 3;
		static constexpr std::uint32_t kSkillMoveLockToleranceKey = 4;
	};
}
