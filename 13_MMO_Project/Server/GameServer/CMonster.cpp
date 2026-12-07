#include "pch.h"
#include "IncludePacketAll.g.h"
#include "GameDataEnums.h"
#include "CObject.h"
#include "CMonster.h"

namespace GameServer
{
	CMonster::CMonster(uint32 monsterId, GameCoreLib::SCoord2D position, CSpawner *pSpawner) noexcept
		: CObject(GameData::EObjectType::Monster, position)
		, m_monsterId(monsterId)
		, m_pSpawner(pSpawner)
	{
	}

	CMonster::~CMonster() = default;

	uint32 CMonster::GetMonsterId() const noexcept
	{
		return m_monsterId;
	}

	CSpawner *CMonster::GetSpawner() const noexcept
	{
		return m_pSpawner;
	}

	Game::SObjectDataUPtr CMonster::MakeSpawnData() const
	{
		auto upData = std::make_unique<Game::SMonsterObjectData>();
		fillSpawnData(*upData);
		upData->m_monsterId = m_monsterId;
		return upData;
	}

	double CMonster::getMoveSpeedCmPerSecond() const noexcept
	{
		return 0.0;
	}
}
