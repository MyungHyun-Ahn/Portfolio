#include "pch.h"
#include <cmath>
#include <numbers>
#include "CClientManager.h"
#include "CClient.h"
#include "GameClient.g.h"
#include "Interface/SDummyEvent.h"
#include "Interface/IDummyBehavior.h"
#include "Move/SMoveBehaviorConfig.h"
#include "Move/SMoveStats.h"
#include "CDummyClient.h"
#include "Move/CMoveBehavior.h"

namespace DummyClient::Move
{
	CMoveBehavior::CMoveBehavior(const SMoveBehaviorConfig &config, SMoveStats &stats)
		: m_config(config)
		, m_stats(stats)
		, m_random(std::random_device{}())
	{
	}

	void CMoveBehavior::OnEvent(CDummyClient &client, const Interface::SDummyEvent &event) noexcept
	{
		switch (event.m_type)
		{
		case Interface::EDummyEvent::Ready:
			m_isMoving = false;
			m_hasAnchor = false;
			// 입장 직후 모든 봇이 한꺼번에 출발하지 않도록 대기부터 시작한다.
			startIdle(event.As<Interface::SReadyEvent>().m_now);
			break;
		case Interface::EDummyEvent::Update:
			onUpdate(client, event.As<Interface::SUpdateEvent>().m_now);
			break;
		case Interface::EDummyEvent::SelfArrived:
			onSelfArrived(event.As<Interface::SSelfArrivedEvent>().m_now);
			break;
		case Interface::EDummyEvent::Leave:
			// 자기 이동 상태는 공용 GameClient가 단절·재입장 때 초기화한다.
			m_isMoving = false;
			break;
		default:
			break;
		}
	}

	void CMoveBehavior::onUpdate(CDummyClient &client, TClock::time_point now) noexcept
	{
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
		// 한 번 뽑아 앞 구간이면 정지, 다음 구간이면 방향 전환이다.
		const DWORD roll = pickBetween(0, SMoveBehaviorConfig::kProbabilityScale - 1);
		if (roll < m_config.m_stopProbabilityBps)
		{
			stopMove(client, now);
		}
		else if (roll < m_config.m_stopProbabilityBps + m_config.m_redirectProbabilityBps)
		{
			startMove(client, now);
		}
	}

	void CMoveBehavior::onSelfArrived(TClock::time_point now) noexcept
	{
		if (!m_isMoving)
		{
			return;
		}
		++m_stats.m_arrived;
		m_isMoving = false;
		startIdle(now);
	}

	// 현재 위치에서 최소~최대 거리 안의 무작위 지점을 클릭한다. 맵 밖이나 장애물이면 공용 StartSelfMove가 가장 가까운 땅으로 옮긴다.
	// 반경을 설정하면 입장 위치 중심 원 안에서 고른다(면적 균등).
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
		double distanceCm = pickBetween(m_config.m_minDistanceCm, m_config.m_maxDistanceCm);
		auto position = selfMovement->GetPosition();
		if (m_config.m_areaRadiusCm > 0)
		{
			if (!m_hasAnchor)
			{
				m_anchor = position;
				m_hasAnchor = true;
			}
			position = m_anchor;
			distanceCm = m_config.m_areaRadiusCm * std::sqrt(pickBetween(0, kAngleSteps) / static_cast<double>(kAngleSteps));
		}
		if (!client.RequestSelfMove(position.m_xCm + distanceCm * std::cos(angle), position.m_yCm + distanceCm * std::sin(angle)))
		{
			client.Fail("move_start_send_failed");
			return;
		}
		if (m_isMoving)
		{
			++m_stats.m_redirected;
		}
		m_isMoving = true;
		m_nextDecision = now + TMilliseconds(m_config.m_decisionIntervalMilliseconds);
	}

	// 이동 중 그 자리에서 멈추고 도착과 같이 쉰다.
	void CMoveBehavior::stopMove(CDummyClient &client, TClock::time_point now) noexcept
	{
		if (!client.RequestSelfStop())
		{
			client.Fail("move_stop_send_failed");
			return;
		}
		++m_stats.m_stopped;
		m_isMoving = false;
		startIdle(now);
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
