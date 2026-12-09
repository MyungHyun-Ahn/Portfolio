#pragma once

namespace GameData::Server::GameCheck
{
	// 서버가 클라이언트의 요청을 검증할 때 쓰는 값(허용 오차 등)을 모은 표다.
	// 값을 읽는 Get 함수들은 Validate()를 통과한 뒤에만 부른다. 항목이 없으면 서버가 시작하지 않으므로 없는 경우를 다루지 않는다.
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
			return Find(kMoveToleranceKey) != nullptr && Find(kSkillRangeToleranceKey) != nullptr &&
				Find(kSkillCooldownToleranceKey) != nullptr && Find(kSkillMoveLockToleranceKey) != nullptr &&
				Find(kSkillCastToleranceKey) != nullptr;
		}

		// 클라이언트가 보고한 좌표와 서버 좌표의 허용 거리(cm)다. 거리가 이 값보다 클 때만 NotiMoveSync로 보정한다.
		[[nodiscard]]
		static std::uint32_t GetMoveToleranceCm()
		{
			return Find(kMoveToleranceKey)->GetValue();
		}

		// 스킬의 사거리와 범위를 검사할 때 대상의 몸 반지름에 더하는 거리(cm)다. 클라이언트와 서버의 좌표 차이를 봐준다.
		[[nodiscard]]
		static std::uint32_t GetSkillRangeToleranceCm()
		{
			return Find(kSkillRangeToleranceKey)->GetValue();
		}

		// 재사용 대기가 이 시간(ms) 이하로 남은 요청은 받아들인다. 클라이언트와 서버의 시각 차이를 봐준다.
		[[nodiscard]]
		static std::uint32_t GetSkillCooldownToleranceMs()
		{
			return Find(kSkillCooldownToleranceKey)->GetValue();
		}

		// 스킬의 이동 잠금이 이 시간(ms) 이하로 남은 이동 요청은 받아들인다. 클라이언트와 서버의 시각 차이를 봐준다.
		[[nodiscard]]
		static std::uint32_t GetSkillMoveLockToleranceMs()
		{
			return Find(kSkillMoveLockToleranceKey)->GetValue();
		}

		// 진행 중인 시전이 이 시간(ms) 이하로 남았으면 그 시전을 먼저 발동하고 새 스킬 요청을 받아들인다. 클라이언트와 서버의 시각 차이를 봐준다.
		[[nodiscard]]
		static std::uint32_t GetSkillCastToleranceMs()
		{
			return Find(kSkillCastToleranceKey)->GetValue();
		}

	private:
		// GameCheckKey의 항목 번호다. 값은 Excel의 Value에서 읽는다.
		static constexpr std::uint32_t kMoveToleranceKey = 1;
		static constexpr std::uint32_t kSkillRangeToleranceKey = 2;
		static constexpr std::uint32_t kSkillCooldownToleranceKey = 3;
		static constexpr std::uint32_t kSkillMoveLockToleranceKey = 4;
		static constexpr std::uint32_t kSkillCastToleranceKey = 5;
	};
}
