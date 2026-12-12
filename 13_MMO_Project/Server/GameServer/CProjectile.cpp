#include "pch.h"
#include "IncludePacketAll.g.h"
#include "GameDataEnums.h"
#include "Server/GameDataAll.g.h"
#include "CObject.h"
#include "CTriggerComponent.h"
#include "CProjectile.h"

namespace GameServer
{
	CProjectile::CProjectile(const GameData::Server::Skill::SSkillRow &skill, GameCoreLib::SCoord2D start, NetEntityId casterId,
		uint32 requestId)
		: CObject(GameData::EObjectType::Projectile, start)
		, m_pSkill(&skill)
		, m_casterId(casterId)
		, m_requestId(requestId)
		, m_remainingHitCount(skill.GetMaxTargetCount())
		, m_trigger(*this)
	{
	}

	const GameData::Server::Skill::SSkillRow &CProjectile::GetSkill() const noexcept
	{
		return *m_pSkill;
	}

	uint32 CProjectile::GetRequestId() const noexcept
	{
		return m_requestId;
	}

	CTriggerComponent &CProjectile::GetTrigger() noexcept
	{
		return m_trigger;
	}

	NetEntityIdVec CProjectile::TakeEnteredIds() noexcept
	{
		return std::exchange(m_enteredIds, {});
	}

	uint32 CProjectile::GetRemainingHitCount() const noexcept
	{
		return m_remainingHitCount;
	}

	void CProjectile::ConsumeHits(uint32 hitCount) noexcept
	{
		m_remainingHitCount -= hitCount;
	}

	Game::SObjectDataUPtr CProjectile::MakeSpawnData() const
	{
		auto upData = std::make_unique<Game::SProjectileObjectData>();
		fillSpawnData(*upData);
		upData->m_casterId = static_cast<uint64>(m_casterId);
		upData->m_skillId = m_pSkill->GetSkillId();
		return upData;
	}

	void CProjectile::OnTriggerEnter(NetEntityId targetId)
	{
		m_enteredIds.push_back(targetId);
	}

	void CProjectile::OnTriggerExit(NetEntityId)
	{
	}

	double CProjectile::getMoveSpeedCmPerSecond() const noexcept
	{
		return static_cast<double>(m_pSkill->GetProjectileSpeedCmPerSec());
	}
}
