#pragma once

#include <cmath>
#include <cstdint>
#include <optional>
#include <unordered_map>
#include "Math/SCoord2D.h"

namespace GameData::Client::Skill
{
	struct SSkillRow;
}

namespace Game
{
	struct SSkillCast
	{
		std::uint32_t m_skillId{};
		std::uint32_t m_requestId{};
		GameCoreLib::Math::SCoord2D m_origin;
		GameCoreLib::Math::SCoord2D m_aim;
	};

	class CSkillState
	{
	public:
		[[nodiscard]] bool GetSelfCastProgress(double& outFraction) const noexcept;
		void SetCastAccepted(std::uint32_t requestId, std::uint32_t skillId, bool accepted) noexcept;
		[[nodiscard]] bool CanUse(std::uint32_t skillId) const noexcept;
		[[nodiscard]] bool Use(const GameData::Client::Skill::SSkillRow& skill, std::uint32_t requestId,
			GameCoreLib::Math::SCoord2D origin, GameCoreLib::Math::SCoord2D aim) noexcept
		{
			return UseIfSent(skill, requestId, origin, aim, []() noexcept { return true; });
		}
		template<class Send>
		[[nodiscard]] bool UseIfSent(const GameData::Client::Skill::SSkillRow& skill, std::uint32_t requestId,
			GameCoreLib::Math::SCoord2D origin, GameCoreLib::Math::SCoord2D aim, Send&& send) noexcept
		{
			static_assert(noexcept(send()));
			if (!prepareCooldown(skill)) return false;
			if (!send())
			{
				cancelCooldown(skill);
				return false;
			}
			commitUse(skill, requestId, origin, aim);
			return true;
		}
		[[nodiscard]] bool IsMoveLocked() const noexcept { return m_moveLockMs > 0; }
		[[nodiscard]] bool IsMoveLockedBy(std::uint32_t requestId) const noexcept
		{
			return IsMoveLocked() && m_lockRequestId == requestId;
		}
		[[nodiscard]] bool SetCastOrigin(std::uint32_t requestId, GameCoreLib::Math::SCoord2D origin) noexcept;
		// 남은 재사용 대기(ms). Step의 입력은 경과 시간(초)이다.
		[[nodiscard]] double GetCooldown(std::uint32_t skillId) const noexcept;
		std::optional<SSkillCast> Step(double deltaSeconds) noexcept;
		void Clear() noexcept;

	private:
		bool prepareCooldown(const GameData::Client::Skill::SSkillRow& skill) noexcept;
		void cancelCooldown(const GameData::Client::Skill::SSkillRow& skill) noexcept;
		void commitUse(const GameData::Client::Skill::SSkillRow& skill, std::uint32_t requestId,
			GameCoreLib::Math::SCoord2D origin, GameCoreLib::Math::SCoord2D aim) noexcept;
		using CooldownUMap = std::unordered_map<std::uint32_t, double>;
		CooldownUMap m_cooldownsMs;
		std::optional<SSkillCast> m_cast;
		double m_castMs{};
		double m_castDurationMs{};
		bool m_castAccepted{};
		double m_moveLockMs{};
		std::uint32_t m_lockRequestId{};
	};
}
