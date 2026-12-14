#include "pch.h"
#include "Object/CObject.h"
#include "Object/Component/CTriggerComponent.h"
#include "Object/SkillObject/CAreaEffect.h"

namespace GameServer::Object::SkillObject
{
	CAreaEffect::CAreaEffect(const GameData::Server::Skill::SSkillRow &skill, const GameCoreLib::Combat::SHitArea &area, NetEntityId casterId,
		uint32 requestId, int32 aimXCm, int32 aimYCm, TimePoint createdAt)
		: CObject(GameData::EObjectType::AreaEffect, area.m_origin)
		, m_pSkill(&skill)
		, m_casterId(casterId)
		, m_requestId(requestId)
		, m_aimXCm(aimXCm)
		, m_aimYCm(aimYCm)
		, m_endsAt(createdAt + std::chrono::milliseconds{skill.GetDurationMs()})
		, m_nextTickAt(createdAt)
		, m_trigger(*this)
	{
		m_trigger.SetArea(area);
	}

	const GameData::Server::Skill::SSkillRow &CAreaEffect::GetSkill() const noexcept
	{
		return *m_pSkill;
	}

	uint32 CAreaEffect::GetRequestId() const noexcept
	{
		return m_requestId;
	}

	TimePoint CAreaEffect::GetEndsAt() const noexcept
	{
		return m_endsAt;
	}

	bool CAreaEffect::ConsumeTick(TimePoint now) noexcept
	{
		if (now < m_nextTickAt)
		{
			return false;
		}
		m_nextTickAt += std::chrono::milliseconds{m_pSkill->GetTickIntervalMs()};
		return true;
	}

	Object::Component::CTriggerComponent &CAreaEffect::GetTrigger() noexcept
	{
		return m_trigger;
	}

	Game::SObjectDataUPtr CAreaEffect::MakeSpawnData() const
	{
		auto upData = std::make_unique<Game::SAreaEffectObjectData>();
		fillSpawnData(*upData);
		upData->m_casterId = static_cast<uint64>(m_casterId);
		upData->m_skillId = m_pSkill->GetSkillId();
		upData->m_aimXCm = m_aimXCm;
		upData->m_aimYCm = m_aimYCm;
		return upData;
	}

	void CAreaEffect::OnTriggerEnter(NetEntityId)
	{
	}

	void CAreaEffect::OnTriggerExit(NetEntityId)
	{
	}

	double CAreaEffect::getMoveSpeedCmPerSecond() const noexcept
	{
		return 0.0;
	}
}
