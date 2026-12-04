#include "pch.h"
#include <cmath>
#include "CClientManager.h"
#include "CClient.h"
#include "GameClient.g.h"
#include "IDummyValidator.h"
#include "SMoveStats.h"
#include "CDummyClient.h"
#include "CMoveValidator.h"

namespace Game
{
	CMoveValidator::CMoveValidator(SMoveStats &stats)
		: m_stats(stats)
	{
	}

	// 응답을 받지 못한 요청은 미응답으로 센다. 강제 종료는 응답을 기다리지 않고 닫는 것이므로 버린 요청으로 따로 센다.
	void CMoveValidator::OnLeave(CDummyClient &client) noexcept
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

	void CMoveValidator::OnMoveRequested(CDummyClient &, TClock::time_point now) noexcept
	{
		++m_stats.m_requested;
		m_pendingSendTimes.push_back(now);
	}

	// 요청 하나에 응답 하나만 온다. 대기 중인 요청이 없는 응답과 거절은 실패다(Ready인 봇만 유효한 클릭을 보낸다).
	void CMoveValidator::OnMoveStartResponse(CDummyClient &client, GameData::EResultCode result) noexcept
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
		const auto elapsed = TClock::now() - m_pendingSendTimes.front();
		m_pendingSendTimes.pop_front();
		++m_stats.m_responded;
		m_stats.RecordResponseTime(static_cast<UINT64>(std::chrono::duration_cast<std::chrono::microseconds>(elapsed).count()));
		if (result != GameData::EResultCode::Success)
		{
			++m_stats.m_rejected;
			client.Fail("move_start_rejected", static_cast<DWORD>(result));
		}
	}

	void CMoveValidator::OnSelfMoveSync(CDummyClient &, GameCoreLib::SCoord2D before, GameCoreLib::SCoord2D synced,
		bool isApplied) noexcept
	{
		m_stats.RecordSync(std::hypot(synced.m_xCm - before.m_xCm, synced.m_yCm - before.m_yCm), isApplied);
	}
}
