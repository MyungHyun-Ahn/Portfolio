#include "pch.h"
#include "IncludePacketAll.g.h"
#include "IncludeDbAll.h"
#include "DbPacketConversions.h"
#include "GameDataEnums.h"
#include "CObject.h"
#include "CSkillManager.h"
#include "CCharacter.h"

namespace GameServer
{
	CCharacter::CCharacter(PlayerId playerId, Database::GameDB::Player::SDbCharacterUPtr upRecord) noexcept
		: CObject(GameData::EObjectType::Character, {})
		, m_playerId(playerId)
		, m_upRecord(std::move(upRecord))
		, m_skillManager(*this)
	{
	}

	CCharacter::~CCharacter() = default;

	PlayerId CCharacter::GetPlayerId() const noexcept
	{
		return m_playerId;
	}

	Game::SCharacterData CCharacter::GetCharacterData() const noexcept
	{
		return Database::GameDB::Player::ToCharacterData(*m_upRecord);
	}

	const Database::GameDB::Player::SDbCharacter &CCharacter::GetRecord() const noexcept
	{
		return *m_upRecord;
	}

	CSkillManager &CCharacter::GetSkillManager() noexcept
	{
		return m_skillManager;
	}

	Game::SObjectDataUPtr CCharacter::MakeSpawnData() const
	{
		auto upData = std::make_unique<Game::SCharacterObjectData>();
		fillSpawnData(*upData);
		upData->m_nickname = m_upRecord->m_nickname;
		return upData;
	}

	double CCharacter::getMoveSpeedCmPerSecond() const noexcept
	{
		return static_cast<double>(m_upRecord->m_moveSpeedCmPerSecond);
	}
}