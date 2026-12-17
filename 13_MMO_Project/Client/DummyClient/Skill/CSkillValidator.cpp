#include "pch.h"
#include <algorithm>
#include "CClientManager.h"
#include "CClient.h"
#include "GameClient.g.h"
#include "Interface/SDummyEvent.h"
#include "Interface/IDummyValidator.h"
#include "Skill/SSkillStats.h"
#include "CDummyClient.h"
#include "Skill/CSkillValidator.h"

namespace DummyClient::Skill
{
	CSkillValidator::CSkillValidator(SSkillStats &stats)
		: m_stats(stats)
	{
	}

	void CSkillValidator::OnEvent(CDummyClient &client, const Interface::SDummyEvent &event) noexcept
	{
		switch (event.m_type)
		{
		case Interface::EDummyEvent::Leave:
			onLeave(client);
			break;
		case Interface::EDummyEvent::SkillRequested:
		{
			const auto &requested = event.As<Interface::SSkillRequestedEvent>();
			++m_stats.m_skills[requested.m_skillId].m_requested;
			m_pendingSkills.emplace_back(requested.m_requestId, requested.m_skillId, requested.m_sentTime);
			break;
		}
		case Interface::EDummyEvent::SkillResponse:
			onSkillResponse(client, event.As<Interface::SSkillResponseEvent>());
			break;
		case Interface::EDummyEvent::ObservedSkillHit:
			onSkillHit(client, event.As<Interface::SObservedSkillHitEvent>());
			break;
		default:
			break;
		}
	}

	// 응답을 받지 못한 요청은 미응답으로 센다. 강제 종료는 응답을 기다리지 않고 닫는 것이므로 버린 요청으로 따로 센다.
	void CSkillValidator::onLeave(CDummyClient &client) noexcept
	{
		if (client.IsAbruptClose())
		{
			m_stats.m_abandoned += m_pendingSkills.size();
		}
		else
		{
			m_stats.m_unanswered += m_pendingSkills.size();
		}
		m_pendingSkills.clear();
	}

	// 요청 하나에 응답 하나만 오고, 응답의 요청 번호와 스킬은 보낸 요청과 같아야 한다.
	// 요청 번호까지 보므로 같은 스킬의 이전 응답이 중복으로 오고 이번 응답이 빠진 경우도 잡는다.
	void CSkillValidator::onSkillResponse(CDummyClient &client, const Interface::SSkillResponseEvent &event) noexcept
	{
		if (m_pendingSkills.empty())
		{
			++m_stats.m_unexpectedResponses;
			client.Fail("skill_response_unexpected");
			return;
		}
		const auto [requestId, skillId, sentTime] = m_pendingSkills.front();
		m_pendingSkills.pop_front();
		if (event.m_requestId != requestId)
		{
			client.Fail("skill_response_request_mismatch", event.m_requestId, requestId);
			return;
		}
		if (event.m_skillId != skillId)
		{
			client.Fail("skill_response_mismatch", event.m_skillId, skillId);
			return;
		}
		const auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(TClock::now() - sentTime);
		m_stats.RecordResponseTime(static_cast<UINT64>(elapsed.count()));
		SPerSkillStats &skillStats = m_stats.m_skills[skillId];
		if (event.m_result != GameData::EResultCode::Success)
		{
			++m_stats.m_rejections[static_cast<size_t>(event.m_result)];
			++skillStats.m_rejected;
			return;
		}
		++skillStats.m_approved;
		if (std::find(m_approvedSkillIds.begin(), m_approvedSkillIds.end(), skillId) == m_approvedSkillIds.end())
		{
			m_approvedSkillIds.push_back(skillId);
		}
	}

	// 내가 시전자인 타격만 센다. 지속 범위·투사체의 타격도 시전자가 나로 온다.
	// 서버는 대상 자리의 섹터를 보는 플레이어에게만 보내므로, 시야 밖에서 맞은 타격은 빠진다.
	// 몬스터는 리스폰 때 새 NetEntityId로 나오고 죽으면 바로 빠지므로, 체력 0 항목은 대상이 바뀔 때만 처치로 센다
	// (서버는 한 대상의 타를 연달아 보내고, 남은 타수도 체력 0으로 온다).
	void CSkillValidator::onSkillHit(CDummyClient &client, const Interface::SObservedSkillHitEvent &event) noexcept
	{
		std::uint64_t selfId = 0;
		int x = 0;
		int y = 0;
		if (!client.GetWorldEntry().GetSelfSpawn(selfId, x, y) || event.m_casterId != selfId)
		{
			return;
		}
		if (std::find(m_approvedSkillIds.begin(), m_approvedSkillIds.end(), event.m_skillId) == m_approvedSkillIds.end())
		{
			client.Fail("skill_hit_unapproved", event.m_skillId, event.m_targetId);
			return;
		}
		SPerSkillStats &skillStats = m_stats.m_skills[event.m_skillId];
		++skillStats.m_hits;
		skillStats.m_damage += event.m_damage;
		if (event.m_hp == 0 && event.m_targetId != m_lastKilledTargetId)
		{
			m_lastKilledTargetId = event.m_targetId;
			++m_stats.m_kills;
		}
	}
}
