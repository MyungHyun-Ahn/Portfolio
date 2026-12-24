#include "pch.h"
#include "Object/CObject.h"
#include "Skill/CSkillManager.h"
#include "Object/CUnit.h"
#include "Object/Component/CTriggerComponent.h"
#include "Object/SkillObject/CSkillObject.h"
#include "Map/CListPacketManager.h"
#include "Map/Sector/CSector.h"
#include "Map/Sector/CSectorGrid.h"
#include "Contents/CPlayerContents.h"
#include "Map/CMap.h"

namespace GameServer::Object::SkillObject
{
	CSkillObject::CSkillObject(GameData::EObjectType objectType, GameCoreLib::Geometry::SCoord2D position,
		const GameData::Server::Skill::SSkillRow &skill, GameData::EObjectType targetType, NetEntityId casterId, uint32 requestId)
		: CObject(objectType, position)
		, m_pSkill(&skill)
		, m_requestId(requestId)
		, m_trigger(*this, targetType)
		, m_casterId(casterId)
	{
	}

	void CSkillObject::OnTriggerEnter(NetEntityId)
	{
	}

	void CSkillObject::OnTriggerExit(NetEntityId)
	{
	}

	std::vector<Object::CUnit *> CSkillObject::collectTargets(const Map::CMap &map, const NetEntityIdVec &targetIds,
		size_t maxCount) const
	{
		// 트리거는 만들 때 정한 종류의 살아 있는 객체만 겹침에 넣는다.
		std::vector<Object::CUnit *> targets;
		targets.reserve((std::min)(targetIds.size(), maxCount));
		for (const NetEntityId targetId : targetIds)
		{
			if (targets.size() == maxCount)
			{
				break;
			}
			targets.push_back(static_cast<Object::CUnit *>(map.FindObject(targetId)));
		}
		return targets;
	}
}
