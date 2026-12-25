#include "pch.h"
#include "Object/CObject.h"
#include "Skill/CSkillManager.h"
#include "Object/CUnit.h"
#include "Object/Monster/CMonsterAI.h"
#include "Object/Monster/CMonster.h"
#include "Map/Spawner/CSpawner.h"

namespace GameServer::Object::Monster
{
	CMonster::CMonster(uint32 monsterId, GameCoreLib::Geometry::SCoord2D position, Map::Spawner::CSpawner *pSpawner) noexcept
		: CMonster(*GameData::Server::Monster::CMonsterTable::Find(monsterId), position, pSpawner)
	{
	}

	CMonster::CMonster(const GameData::Server::Monster::SMonsterRow &data, GameCoreLib::Geometry::SCoord2D position,
		Map::Spawner::CSpawner *pSpawner) noexcept
		: CUnit(GameData::EObjectType::Monster, position, data.GetMaxHp(), data.GetMaxHp(), data.GetAttack(), data.GetDefense())
		, m_pData(&data)
		, m_pSpawner(pSpawner)
		, m_ai(*this, data)
	{
	}

	CMonster::~CMonster() = default;

	uint32 CMonster::GetMonsterId() const noexcept
	{
		return m_pData->GetMonsterId();
	}

	Map::Spawner::CSpawner *CMonster::GetSpawner() const noexcept
	{
		return m_pSpawner;
	}

	uint32 CMonster::GetBodyRadiusCm() const noexcept
	{
		return m_pData->GetHitRadiusCm();
	}

	CMonsterAI &CMonster::GetAI() noexcept
	{
		return m_ai;
	}

	void CMonster::OnDamaged(const CUnit &attacker)
	{
		m_ai.OnDamaged(attacker);
	}

	void CMonster::OnDeath()
	{
		MHLib::utils::g_pLogger->WriteLog(MHLib::utils::ELogLevel::Debug, L"GameServer", 0, std::source_location::current(),
			L"event=monster_died monster_id=%u net_entity_id=%llu | 몬스터가 죽었습니다.", GetMonsterId(), static_cast<uint64>(GetNetEntityId()));

		// 스포너가 낸 몬스터가 아니면 다시 나오지 않는다.
		if (m_pSpawner != nullptr)
		{
			m_pSpawner->EnqueueRespawn(GetMonsterId(), std::chrono::steady_clock::now());
		}
	}

	GameData::EObjectType CMonster::GetEnemyType() const noexcept
	{
		return GameData::EObjectType::Character;
	}

	std::optional<PlayerId> CMonster::GetSelfPlayerId() const noexcept
	{
		return std::nullopt;
	}

	uint32 CMonster::GetSkillRangeToleranceCm() const noexcept
	{
		return 0;
	}

	bool CMonster::OnSkillResult(GameData::EResultCode, const Game::SReqSkill &)
	{
		return true;
	}

	Game::SObjectDataUPtr CMonster::MakeSpawnData() const
	{
		auto upData = std::make_unique<Game::SMonsterObjectData>();
		fillSpawnData(*upData);
		upData->m_monsterId = m_pData->GetMonsterId();
		upData->m_hp = GetHp();
		upData->m_maxHp = GetMaxHp();
		return upData;
	}

	double CMonster::getMoveSpeedCmPerSecond() const noexcept
	{
		return static_cast<double>(m_pData->GetMoveSpeedCmPerSec());
	}
}
