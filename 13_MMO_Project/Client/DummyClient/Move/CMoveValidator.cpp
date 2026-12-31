#include "pch.h"
#include "CClientManager.h"
#include "CClient.h"
#include "GameClient.g.h"
#include "Interface/SDummyEvent.h"
#include "Interface/IDummyValidator.h"
#include "Move/SMoveStats.h"
#include "CDummyClient.h"
#include "Move/CMoveValidator.h"

namespace DummyClient::Move
{
	CMoveValidator::CMoveValidator(SMoveStats &stats)
		: m_stats(stats)
	{
	}

	void CMoveValidator::OnEvent(CDummyClient &client, const Interface::SDummyEvent &event) noexcept
	{
		switch (event.m_type)
		{
		case Interface::EDummyEvent::Leave:
			onLeave(client);
			break;
		case Interface::EDummyEvent::MoveRequested:
			++m_stats.m_requested;
			m_pendingSendTimes.push_back(event.As<Interface::SMoveRequestedEvent>().m_sentTime);
			break;
		case Interface::EDummyEvent::SkillRequested:
			m_lastSkillSentTime = event.As<Interface::SSkillRequestedEvent>().m_sentTime;
			break;
		case Interface::EDummyEvent::MoveStartResponse:
			onMoveResponse(client, event.As<Interface::SMoveStartResponseEvent>().m_result, "move_start_rejected");
			break;
		case Interface::EDummyEvent::MoveStopResponse:
			onMoveResponse(client, event.As<Interface::SMoveStopResponseEvent>().m_result, "move_stop_rejected");
			break;
		case Interface::EDummyEvent::SelfMoveSync:
			onSelfMoveSync(event.As<Interface::SSelfMoveSyncEvent>());
			break;
		default:
			break;
		}
	}

	// 응답을 받지 못한 요청은 미응답으로 센다. 강제 종료는 응답을 기다리지 않고 닫는 것이므로 버린 요청으로 따로 센다.
	void CMoveValidator::onLeave(CDummyClient &client) noexcept
	{
		if (client.IsAbruptClose())
		{
			m_stats.m_abandoned += m_pendingSendTimes.size();
		}
		else
		{
			m_stats.m_unanswered += m_pendingSendTimes.size();
		}
		m_pendingSendTimes.clear();
	}

	// 요청 하나에 응답 하나만 온다. 서버는 시작·정지 요청을 받은 순서대로 응답하므로 한 대기열로 짝짓는다.
	// 대기 중인 요청이 없는 응답과 거절은 실패다(Ready인 봇만 유효한 클릭을 보낸다).
	void CMoveValidator::onMoveResponse(CDummyClient &client, GameData::EResultCode result, const char *pRejectedReason) noexcept
	{
		if (!client.IsReady())
		{
			return;
		}
		if (m_pendingSendTimes.empty())
		{
			++m_stats.m_unexpectedResponses;
			client.Fail("move_response_unexpected");
			return;
		}
		const auto sentTime = m_pendingSendTimes.front();
		const auto elapsed = TClock::now() - sentTime;
		m_pendingSendTimes.pop_front();
		++m_stats.m_responded;
		m_stats.RecordResponseTime(static_cast<UINT64>(std::chrono::duration_cast<std::chrono::microseconds>(elapsed).count()));
		if (result != GameData::EResultCode::Success)
		{
			// 죽은 것을 알기 전에 보낸 요청은 거절된다. 체력 0이 거절보다 먼저 오므로 받은 때의 상태로 구분할 수 있다.
			if (client.IsSelfDead())
			{
				++m_stats.m_rejectedByDeath;
				return;
			}
			++m_stats.m_rejected;
			// 스킬 이동 잠금 거절을 서버 로그(remaining_lock_ms)와 맞춰 보도록, 마지막 스킬 송신부터 이 요청 송신까지(us)를 남긴다.
			UINT64 sinceSkillUs = 0;
			if (m_lastSkillSentTime != TClock::time_point{})
			{
				sinceSkillUs = static_cast<UINT64>(std::chrono::duration_cast<std::chrono::microseconds>(sentTime - m_lastSkillSentTime).count());
			}
			client.Fail(pRejectedReason, static_cast<DWORD>(result), sinceSkillUs);
		}
	}

	void CMoveValidator::onSelfMoveSync(const Interface::SSelfMoveSyncEvent &event) noexcept
	{
		m_stats.RecordSync(GameCoreLib::Geometry::GetDistance(event.m_before, event.m_synced), event.m_isApplied);
	}
}
