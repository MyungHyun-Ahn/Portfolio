#include "pch.h"
#include "Object/CObject.h"
#include "Object/Component/CTriggerComponent.h"
#include "Object/SkillObject/CSkillObject.h"
#include "Object/SkillObject/CAreaEffect.h"
#include "Skill/CSkillManager.h"

namespace GameServer::Object::SkillObject
{
	CAreaEffect::CAreaEffect(const GameData::Server::Skill::SSkillRow &skill, const GameCoreLib::Geometry::SShape &area,
		NetEntityId casterId, uint32 requestId, int32 aimXCm, int32 aimYCm, TimePoint createdAt)
		: CSkillObject(GameData::EObjectType::AreaEffect, area.m_origin, skill, casterId, requestId)
		, m_aimXCm(aimXCm)
		, m_aimYCm(aimYCm)
		, m_endsAt(createdAt + std::chrono::milliseconds{skill.GetDurationMs()})
		, m_nextTickAt(createdAt)
	{
		m_trigger.SetArea(area);
	}

	Game::SObjectDataUPtr CAreaEffect::MakeSpawnData() const
	{
		auto upData = std::make_unique<Game::SAreaEffectObjectData>();
		fillSkillSpawnData(*upData);
		upData->m_aimXCm = m_aimXCm;
		upData->m_aimYCm = m_aimYCm;
		return upData;
	}

	CSkillObject::EUpdateResult CAreaEffect::UpdateSkill(Skill::CSkillManager &manager, Map::CMap &map, TimePoint now, double)
	{
		// 1. 끝난 장판은 틱보다 먼저 본다. 끝나는 시각에는 피해 없이 사라진다.
		if (m_endsAt <= now)
		{
			return EUpdateResult::Finished;
		}

		// 2. 겹침을 갱신한다. 틱 시각이 지났으면 지금 겹친 몬스터에게 순회 순서대로 MaxTargetCount까지 피해를 준다.
		//    장판마다 겹침 갱신과 틱을 이어서 하므로, 앞 장판이 죽인 몬스터는 뒤 장판의 겹침에서 빠진다.
		m_trigger.Update(map);
		if (consumeTick(now))
		{
			const std::vector<Object::Monster::CMonster *> targets =
				collectTargets(map, m_trigger.GetOverlaps(), m_pSkill->GetMaxTargetCount());
			if (!targets.empty())
			{
				manager.ApplyHits(*m_pSkill, m_requestId, targets);
			}
		}
		return EUpdateResult::Continue;
	}

	bool CAreaEffect::consumeTick(TimePoint now) noexcept
	{
		if (now < m_nextTickAt)
		{
			return false;
		}
		m_nextTickAt += std::chrono::milliseconds{m_pSkill->GetTickIntervalMs()};
		return true;
	}

	double CAreaEffect::getMoveSpeedCmPerSecond() const noexcept
	{
		return 0.0;
	}
}
