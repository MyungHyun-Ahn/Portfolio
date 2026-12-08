#include "pch.h"
#include "IncludePacketAll.g.h"
#include "GameDataEnums.h"
#include "Server/GameDataAll.g.h"
#include "CObject.h"
#include "CMonster.h"

namespace GameServer
{
	CMonster::CMonster(uint32 monsterId, GameCoreLib::SCoord2D position, CSpawner *pSpawner) noexcept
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

	CSpawner *CMonster::GetSpawner() const noexcept
	{
		return m_pSpawner;
	}

	uint32 CMonster::GetDefense() const noexcept
	{
		return m_pData->GetDefense();
	}

	uint32 CMonster::GetHitRadiusCm() const noexcept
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
