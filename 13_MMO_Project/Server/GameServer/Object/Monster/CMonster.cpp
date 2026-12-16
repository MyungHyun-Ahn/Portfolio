#include "pch.h"
#include "Object/CObject.h"
#include "Object/Monster/CMonster.h"
#include "Map/Spawner/CSpawner.h"

namespace GameServer::Object::Monster
{
	CMonster::CMonster(uint32 monsterId, GameCoreLib::Geometry::SCoord2D position, Map::Spawner::CSpawner *pSpawner) noexcept
		: CObject(GameData::EObjectType::Monster, position)
		, m_pData(GameData::Server::Monster::CMonsterTable::Find(monsterId))
		, m_pSpawner(pSpawner)
		, m_hp(m_pData->GetMaxHp())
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

	uint32 CMonster::GetDefense() const noexcept
	{
		return m_pData->GetDefense();
	}

	uint32 CMonster::GetBodyRadiusCm() const noexcept
	{
		return m_pData->GetHitRadiusCm();
	}

	uint32 CMonster::ApplyDamage(uint32 damage) noexcept
	{
		m_hp -= (std::min)(m_hp, damage);
		return m_hp;
	}

	bool CMonster::IsDead() const noexcept
	{
		return m_hp == 0;
	}

	bool CMonster::CanBeDetected() const noexcept
	{
		return !IsDead();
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

	Game::SObjectDataUPtr CMonster::MakeSpawnData() const
	{
		auto upData = std::make_unique<Game::SMonsterObjectData>();
		fillSpawnData(*upData);
		upData->m_monsterId = m_pData->GetMonsterId();
		upData->m_hp = m_hp;
		upData->m_maxHp = m_pData->GetMaxHp();
		return upData;
	}

	double CMonster::getMoveSpeedCmPerSecond() const noexcept
	{
		return 0.0;
	}
}
