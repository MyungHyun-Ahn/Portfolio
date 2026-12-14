#include "CSkillState.h"
#include <string>
#include "Common/GameDataEnums.h"
#include "Client/Skill/Skill.h"

namespace Game
{
	bool CSkillState::CanUse(std::uint32_t skillId) const noexcept
	{
		return !m_cast && !m_cooldownsMs.contains(skillId);
	}

	double CSkillState::GetCooldown(std::uint32_t skillId) const noexcept
	{
		const auto it = m_cooldownsMs.find(skillId);
		return it == m_cooldownsMs.end() ? 0 : it->second;
	}

	bool CSkillState::prepareCooldown(const GameData::Client::Skill::SSkillRow& skill) noexcept
	{
		if (!CanUse(skill.GetSkillId())) return false;
		if (!skill.GetCooldownMs()) return true;
		try
		{
			return m_cooldownsMs.emplace(skill.GetSkillId(), skill.GetCooldownMs()).second;
		}
		catch (const std::bad_alloc&)
		{
			return false;
		}
	}

	void CSkillState::cancelCooldown(const GameData::Client::Skill::SSkillRow& skill) noexcept
	{
		m_cooldownsMs.erase(skill.GetSkillId());
	}

	void CSkillState::commitUse(const GameData::Client::Skill::SSkillRow& skill, std::uint32_t requestId,
		GameCoreLib::Math::SCoord2D origin, GameCoreLib::Math::SCoord2D aim) noexcept
	{
		if (skill.GetMoveLockMs() > 0 && skill.GetMoveLockMs() >= m_moveLockMs)
		{
			m_moveLockMs = skill.GetMoveLockMs();
			m_lockRequestId = requestId;
		}
		m_castDurationMs = skill.GetCastTimeMs();
		m_castMs = m_castDurationMs;
		m_castAccepted = false;
		if (m_castMs > 0)
		{
			m_cast = SSkillCast{skill.GetSkillId(), requestId, origin, aim};
		}
	}

	void CSkillState::Clear() noexcept
	{
		m_cast.reset();
		m_castMs = 0;
		m_moveLockMs = 0;
		m_lockRequestId = 0;
	}

	void CSkillState::SetCastAccepted(std::uint32_t requestId, std::uint32_t skillId, bool accepted) noexcept
	{
		if (m_cast && m_cast->m_requestId == requestId && m_cast->m_skillId == skillId)
		{
			m_castAccepted = accepted;
		}
	}

	bool CSkillState::GetSelfCastProgress(double& outFraction) const noexcept
	{
		if (!m_cast || !m_castAccepted)
		{
			return false;
		}
		outFraction = 1.0 - m_castMs / m_castDurationMs;
		return true;
	}

	bool CSkillState::SetCastOrigin(std::uint32_t requestId, GameCoreLib::Math::SCoord2D origin) noexcept
	{
		if (!m_cast || m_cast->m_requestId != requestId)
		{
			return false;
		}
		m_cast->m_origin = origin;
		return true;
	}

	std::optional<SSkillCast> CSkillState::Step(double deltaSeconds) noexcept
	{
		if (!(deltaSeconds > 0) || !std::isfinite(deltaSeconds)) return std::nullopt;
		const double elapsedMs = deltaSeconds * 1000.0;
		m_moveLockMs = m_moveLockMs > elapsedMs ? m_moveLockMs - elapsedMs : 0;
		for (auto it = m_cooldownsMs.begin(); it != m_cooldownsMs.end();)
		{
			it->second -= elapsedMs;
			if (it->second <= 0)
			{
				it = m_cooldownsMs.erase(it);
			}
			else
			{
				++it;
			}
		}
		if (m_cast && (m_castMs -= elapsedMs) <= 0)
		{
			const auto completed = m_cast;
			m_cast.reset();
			return completed;
		}
		return std::nullopt;
	}
}
