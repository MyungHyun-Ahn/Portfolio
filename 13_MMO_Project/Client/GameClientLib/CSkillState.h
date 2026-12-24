#pragma once

#include <cmath>
#include <cstdint>
#include <optional>
#include <unordered_map>
#include "Geometry/SCoord2D.h"

namespace GameData::Client::Skill
{
	struct SSkillRow;
}

namespace GameClientLib
{
	struct SSkillCast
	{
		std::uint32_t m_skillId{};
		std::uint32_t m_requestId{};
		GameCoreLib::Geometry::SCoord2D m_origin;
		GameCoreLib::Geometry::SCoord2D m_aim;
	};

	class CSkillState
	{
	public:
		[[nodiscard]] bool GetSelfCastProgress(double& outFraction) const noexcept;
		void SetCastAccepted(std::uint32_t requestId, std::uint32_t skillId, bool accepted) noexcept;
		[[nodiscard]] bool CanUse(std::uint32_t skillId) const noexcept;
		[[nodiscard]] bool Use(const GameData::Client::Skill::SSkillRow& skill, std::uint32_t requestId,
			GameCoreLib::Geometry::SCoord2D origin, GameCoreLib::Geometry::SCoord2D aim) noexcept
		{
			return TryUseAndSend(skill, requestId, origin, aim, []() noexcept { return true; });
		}
		template<class Send>
		[[nodiscard]] bool TryUseAndSend(const GameData::Client::Skill::SSkillRow& skill, std::uint32_t requestId,
			GameCoreLib::Geometry::SCoord2D origin, GameCoreLib::Geometry::SCoord2D aim, Send&& send) noexcept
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
		// 승인 응답을 기다리는 잠금 요청이 있거나 센 잠금이 남았으면 잠겨 있다.
		[[nodiscard]] bool IsMoveLocked() const noexcept { return m_moveLockMs > 0 || m_waitLockRequestId != 0; }
		[[nodiscard]] bool IsMoveLockedBy(std::uint32_t requestId) const noexcept
		{
			return IsMoveLocked() && m_lockRequestId == requestId;
		}
		// 스킬 응답마다 부른다. moveLockMs는 응답한 스킬의 이동 잠금이다.
		void OnSkillResponse(std::uint32_t requestId, bool accepted, double moveLockMs) noexcept;
		// 시전 중인 요청의 기준점을 서버가 알린 점으로 바꾼다. 바꾸지 않았으면 false다.
		[[nodiscard]] bool SetCastOrigin(std::uint32_t requestId, GameCoreLib::Geometry::SCoord2D origin) noexcept;
		// 남은 재사용 대기(ms). Step의 입력은 경과 시간(초)이다.
		[[nodiscard]] double GetRemainingCooldownMs(std::uint32_t skillId) const noexcept;
		std::optional<SSkillCast> Step(double deltaSeconds) noexcept;
		void Clear() noexcept;

	private:
		bool prepareCooldown(const GameData::Client::Skill::SSkillRow& skill) noexcept;
		void cancelCooldown(const GameData::Client::Skill::SSkillRow& skill) noexcept;
		void commitUse(const GameData::Client::Skill::SSkillRow& skill, std::uint32_t requestId,
			GameCoreLib::Geometry::SCoord2D origin, GameCoreLib::Geometry::SCoord2D aim) noexcept;
		using CooldownUMap = std::unordered_map<std::uint32_t, double>;
		CooldownUMap m_cooldownsMs;
		std::optional<SSkillCast> m_cast;
		double m_castMs{};
		double m_castDurationMs{};
		bool m_castAccepted{};
		double m_moveLockMs{};
		std::uint32_t m_lockRequestId{};
		// 승인 응답을 기다리는 첫·마지막 잠금 요청, 기다리는 잠금 중 가장 긴 길이, 그동안 승인된 잠금 중 가장 긴 길이.
		std::uint32_t m_waitFirstLockRequestId{};
		std::uint32_t m_waitLockRequestId{};
		double m_waitLockMs{};
		double m_acceptedLockMs{};
	};
}
