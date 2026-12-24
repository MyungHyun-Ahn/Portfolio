#include "CSkillState.h"
#include <algorithm>
#include <string>
#include "Common/GameDataEnums.h"
#include "Client/Skill/Skill.h"

namespace GameClientLib
{
	bool CSkillState::CanUse(std::uint32_t skillId) const noexcept
	{
		return !m_cast && !m_cooldownsMs.contains(skillId);
	}

	double CSkillState::GetRemainingCooldownMs(std::uint32_t skillId) const noexcept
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
		GameCoreLib::Geometry::SCoord2D origin, GameCoreLib::Geometry::SCoord2D aim) noexcept
	{
		// 서버는 스킬을 승인한 시각부터 잠근다. 보낸 시각부터 세면 스킬 요청만 늦게 도착했을 때 잠금이 서버보다 먼저 풀려
		// 이동이 거절되므로, 여기서는 이동만 막고 시간은 승인 응답(OnSkillResponse)부터 센다.
		const double lockMs = skill.GetMoveLockMs();
		if (lockMs > 0)
		{
			if (lockMs >= (std::max)(m_moveLockMs, m_waitLockMs))
			{
				m_lockRequestId = requestId;
			}
			if (m_waitLockRequestId == 0)
			{
				m_waitFirstLockRequestId = requestId;
			}
			m_waitLockMs = (std::max)(m_waitLockMs, lockMs);
			m_waitLockRequestId = requestId;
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
		m_waitFirstLockRequestId = 0;
		m_waitLockRequestId = 0;
		m_waitLockMs = 0;
		m_acceptedLockMs = 0;
	}

	// 응답은 보낸 순서대로 온다. 기다리는 마지막 잠금 요청의 응답이 오면, 그때까지 승인된 잠금 중 가장 긴 것을 그 시각부터 센다.
	// 모두 거절이면 서버도 잠그지 않았으므로 새 잠금은 없다. 기다리기 전에 보낸 요청의 응답은 이미 센 잠금이라 보지 않는다.
	void CSkillState::OnSkillResponse(std::uint32_t requestId, bool accepted, double moveLockMs) noexcept
	{
		if (m_waitLockRequestId == 0 || requestId < m_waitFirstLockRequestId)
		{
			return;
		}
		if (accepted)
		{
			m_acceptedLockMs = (std::max)(m_acceptedLockMs, moveLockMs);
		}
		if (requestId != m_waitLockRequestId)
		{
			return;
		}
		m_moveLockMs = (std::max)(m_moveLockMs, m_acceptedLockMs);
		m_waitFirstLockRequestId = 0;
		m_waitLockRequestId = 0;
		m_waitLockMs = 0;
		m_acceptedLockMs = 0;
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

	bool CSkillState::SetCastOrigin(std::uint32_t requestId, GameCoreLib::Geometry::SCoord2D origin) noexcept
	{
		if (!m_cast || m_cast->m_requestId != requestId)
		{
			return false;
		}
		// 조준점과 같으면 방향이 없어 예고도 발동도 그릴 수 없다. 요청할 때의 기준점을 그대로 쓴다.
		if (origin == m_cast->m_aim)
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
