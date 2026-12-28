#include "pch.h"
#include <algorithm>
#include "CClientManager.h"
#include "CClient.h"
#include "GameClient.g.h"
#include "Client/GameDataAll.g.h"
#include "Geometry/Shape.h"
#include "Tables/Common/SkillHitArea.h"
#include "Interface/SDummyEvent.h"
#include "Interface/IDummyBehavior.h"
#include "Hunt/SHuntBehaviorConfig.h"
#include "Hunt/SHuntStats.h"
#include "CDummyClient.h"
#include "Hunt/CHuntBehavior.h"

namespace DummyClient::Hunt
{
	namespace
	{
		// 목록의 ID는 실행 전에 스킬 표에 있는지 확인했다.
		TMilliseconds GetShortestCooldown(const std::vector<std::uint32_t> &skillIds) noexcept
		{
			std::uint32_t shortest = UINT32_MAX;
			for (const std::uint32_t skillId : skillIds)
			{
				shortest = (std::min)(shortest, GameData::Client::Skill::CSkillTable::Find(skillId)->GetCooldownMs());
			}
			return TMilliseconds(shortest);
		}

		double GetShortestReachCm(const std::vector<std::uint32_t> &skillIds) noexcept
		{
			std::uint32_t shortest = UINT32_MAX;
			for (const std::uint32_t skillId : skillIds)
			{
				shortest = (std::min)(shortest, GameData::GetSkillReachCm(*GameData::Client::Skill::CSkillTable::Find(skillId)));
			}
			return static_cast<double>(shortest);
		}
	}

	CHuntBehavior::CHuntBehavior(const SHuntBehaviorConfig &config, SHuntStats &stats)
		: m_config(config)
		, m_stats(stats)
		, m_skillInterval(GetShortestCooldown(config.m_skillIds))
		, m_reachCm(GetShortestReachCm(config.m_skillIds))
		, m_random(std::random_device{}())
	{
	}

	void CHuntBehavior::OnEvent(CDummyClient &client, const Interface::SDummyEvent &event) noexcept
	{
		switch (event.m_type)
		{
		case Interface::EDummyEvent::Ready:
			m_targetId = 0;
			m_nextSearch = event.As<Interface::SReadyEvent>().m_now;
			break;
		case Interface::EDummyEvent::Update:
			onUpdate(client, event.As<Interface::SUpdateEvent>().m_now);
			break;
		case Interface::EDummyEvent::Leave:
			// 재입장하면 시야가 새로 채워지므로 대상을 버린다.
			m_targetId = 0;
			break;
		default:
			break;
		}
	}

	void CHuntBehavior::onUpdate(CDummyClient &client, TClock::time_point now) noexcept
	{
		if (!client.CanStartAction())
		{
			return;
		}
		// 죽은 몬스터는 서버가 바로 맵에서 빼므로 시야에서 사라진 것도 죽은 것으로 본다.
		const auto &objects = client.GetObservedObjects();
		const auto it = objects.find(m_targetId);
		if (it == objects.end() || it->second.m_hp == 0)
		{
			if (now >= m_nextSearch)
			{
				m_nextSearch = now + TMilliseconds(m_config.m_targetSearchIntervalMilliseconds);
				m_targetId = 0;
				pickTarget(client, now);
			}
			return;
		}

		const auto &target = it->second;
		followTarget(client, target);
		if (now < m_nextSkill)
		{
			return;
		}
		if (GameCoreLib::Geometry::GetDistance(client.GetSelfMovement()->GetPosition(), {target.m_xCm, target.m_yCm}) > m_reachCm)
		{
			return;
		}
		m_nextSkill = now + m_skillInterval;
		useSkill(client, target);
	}

	// 시야 안의 살아 있는 몬스터 하나를 무작위로 골라 그 좌표로 걸어간다.
	// 이동을 보내지 못하면(앞 스킬의 이동 잠금) 다음 탐색에 다시 고른다.
	void CHuntBehavior::pickTarget(CDummyClient &client, TClock::time_point now) noexcept
	{
		std::vector<std::uint64_t> candidates;
		for (const auto &[id, object] : client.GetObservedObjects())
		{
			if (object.m_objectType == GameData::EObjectType::Monster && object.m_hp != 0)
			{
				candidates.push_back(id);
			}
		}
		if (candidates.empty())
		{
			return;
		}
		const auto targetId = candidates[std::uniform_int_distribution<size_t>(0, candidates.size() - 1)(m_random)];
		const auto &target = client.GetObservedObjects().at(targetId);
		if (!client.RequestSelfMove(target.m_xCm, target.m_yCm))
		{
			return;
		}
		m_targetId = targetId;
		++m_stats.m_targets;
		// 이미 닿는 대상을 여러 봇이 함께 골라도 같은 순간에 쓰지 않도록, 첫 시도를 간격 안의 무작위 시각까지 미룬다.
		m_nextSkill = now + TMilliseconds(std::uniform_int_distribution<TMilliseconds::rep>(0, m_skillInterval.count())(m_random));
	}

	// 목적지(서 있으면 지금 자리)에서 대상에게 닿지 않으면, 대상의 지금 자리로 목적지를 다시 잡는다.
	// 대상이 닿는 거리 안에서 움직이는 동안에는 새로 요청하지 않는다. 이동을 보내지 못하면(이동 잠금) 다음 갱신에 다시 시도한다.
	void CHuntBehavior::followTarget(CDummyClient &client, const GameClientLib::SObservedObject &target) noexcept
	{
		const auto &self = *client.GetSelfMovement();
		const auto destination = self.GetPath().empty() ? self.GetPosition() : self.GetPath().back();
		if (GameCoreLib::Geometry::GetDistance(destination, {target.m_xCm, target.m_yCm}) <= m_reachCm)
		{
			return;
		}
		if (client.RequestSelfMove(target.m_xCm, target.m_yCm))
		{
			++m_stats.m_follows;
		}
	}

	// 무작위 위치부터 목록을 돌며 처음 보내진 스킬 하나를 쓴다. 쿨타임·시전 중·사거리 밖·대상 없음이면 공용 RequestSkill이 보내지 않는다.
	// 대상 지정 스킬은 대상 ID를, 나머지는 대상 좌표를 조준점으로 쓴다. 대상 자리에 서 있으면 조준점이 내 위치와 같아
	// 방향이 필요한 모양(부채꼴, 직사각형)을 만들 수 없으므로 +X 방향으로 1 cm 옮겨 조준한다. 대상은 몸 반지름 안에 있어 그대로 맞는다.
	void CHuntBehavior::useSkill(CDummyClient &client, const GameClientLib::SObservedObject &target) noexcept
	{
		const size_t count = m_config.m_skillIds.size();
		const size_t start = std::uniform_int_distribution<size_t>(0, count - 1)(m_random);
		const auto self = client.GetSelfMovement()->GetPosition();
		auto aim = GameCoreLib::Geometry::RoundToCm({target.m_xCm, target.m_yCm});
		if (aim == GameCoreLib::Geometry::RoundToCm(self))
		{
			++aim.m_xCm;
		}
		for (size_t index = 0; index < count; ++index)
		{
			// 보낸 요청은 CSkillValidator가 센다.
			if (client.RequestSkill(m_config.m_skillIds[(start + index) % count], m_targetId, aim.m_xCm, aim.m_yCm))
			{
				return;
			}
		}
	}
}
