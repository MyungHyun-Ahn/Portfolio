#include "pch.h"
#include <cmath>
#include <numbers>
#include "CClientManager.h"
#include "CClient.h"
#include "GameClient.g.h"
#include "IDummyBehavior.h"
#include "SMoveBehaviorConfig.h"
#include "SMoveStats.h"
#include "CDummyClient.h"
#include "CMoveBehavior.h"

namespace Game
{
	CMoveBehavior::CMoveBehavior(const SMoveBehaviorConfig &config, DWORD moveTickMilliseconds, SMoveStats &stats)
		: m_config(config)
		, m_stats(stats)
		, m_moveTick(TMilliseconds(moveTickMilliseconds))
		, m_random(std::random_device{}())
	{
	}

	void CMoveBehavior::OnReady(CDummyClient &, TClock::time_point now) noexcept
	{
		m_lastStepTime = now;
		m_unsteppedTime = {};
		m_isMoving = false;
		// 입장 직후 모든 봇이 한꺼번에 출발하지 않도록 대기부터 시작한다.
		startIdle(now);
	}

	void CMoveBehavior::OnUpdate(CDummyClient &client, TClock::time_point now) noexcept
	{
		stepMovement(client, now);
		if (!client.CanStartAction())
		{
			return;
		}
		if (!m_isMoving)
		{
			if (now >= m_idleUntil)
			{
				startMove(client, now);
			}
			return;
		}
		if (now < m_nextDecision)
		{
			return;
		}
		m_nextDecision = now + TMilliseconds(m_config.m_decisionIntervalMilliseconds);
		if (pickBetween(0, SMoveBehaviorConfig::kProbabilityScale - 1) < m_config.m_redirectProbabilityBps)
		{
			startMove(client, now);
		}
	}

	void CMoveBehavior::OnLeave(CDummyClient &client) noexcept
	{
		// 자기 이동 상태는 공용 GameClient가 단절·재입장 때 초기화한다. 응답을 받지 못한 요청은 미응답으로 센다.
		// 강제 종료는 응답을 기다리지 않고 닫는 것이므로 버린 요청으로 따로 센다.
		m_isMoving = false;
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

	// 요청 하나에 응답 하나만 온다. 대기 중인 요청이 없는 응답과 거절은 실패다(Ready인 봇만 유효한 클릭을 보낸다).
	void CMoveBehavior::OnMoveStartResponse(CDummyClient &client, GameData::EResultCode result) noexcept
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

	void CMoveBehavior::OnSelfMoveSync(CDummyClient &, GameCoreLib::SCoord2D before, GameCoreLib::SCoord2D synced,
		bool isApplied) noexcept
	{
		m_stats.RecordSync(std::hypot(synced.m_xCm - before.m_xCm, synced.m_yCm - before.m_yCm), isApplied);
	}

	// 프레임마다가 아니라 서버와 같은 고정 스텝으로 쌓아서 진행한다. 스텝이 어긋나면 서버와 위치가 벌어져 가짜 보정이 생긴다.
	void CMoveBehavior::stepMovement(CDummyClient &client, TClock::time_point now) noexcept
	{
		m_unsteppedTime += now - m_lastStepTime;
		m_lastStepTime = now;
		while (m_unsteppedTime >= m_moveTick)
		{
			m_unsteppedTime -= m_moveTick;
			client.StepNearbyMovement();
			if (client.StepSelfMovement() == EMovementStep::Arrived && m_isMoving)
			{
				++m_stats.m_arrived;
				m_isMoving = false;
				startIdle(now);
			}
		}
	}

	// 현재 위치에서 최소~최대 거리 안의 무작위 지점을 클릭한다. 맵 밖 좌표는 공용 StartSelfMove가 경계로 자른다.
	void CMoveBehavior::startMove(CDummyClient &client, TClock::time_point now) noexcept
	{
		const auto &selfMovement = client.GetSelfMovement();
		if (!selfMovement)
		{
			client.Fail("self_movement_missing");
			return;
		}
		constexpr DWORD kAngleSteps = 3600;
		const double angle = 2 * std::numbers::pi * pickBetween(0, kAngleSteps - 1) / kAngleSteps;
		const double distanceCm = pickBetween(m_config.m_minDistanceCm, m_config.m_maxDistanceCm);
		const auto position = selfMovement->GetPosition();
		if (!client.StartSelfMove(position.m_xCm + distanceCm * std::cos(angle), position.m_yCm + distanceCm * std::sin(angle), false))
		{
			client.Fail("move_start_send_failed");
			return;
		}
		++m_stats.m_requested;
		m_pendingSendTimes.push_back(TClock::now());
		if (m_isMoving)
		{
			++m_stats.m_redirected;
		}
		m_isMoving = true;
		m_nextDecision = now + TMilliseconds(m_config.m_decisionIntervalMilliseconds);
	}

	void CMoveBehavior::startIdle(TClock::time_point now) noexcept
	{
		m_idleUntil = now + TMilliseconds(pickBetween(m_config.m_idleMinMilliseconds, m_config.m_idleMaxMilliseconds));
	}

	DWORD CMoveBehavior::pickBetween(DWORD minValue, DWORD maxValue) noexcept
	{
		return std::uniform_int_distribution<DWORD>(minValue, maxValue)(m_random);
	}
}
