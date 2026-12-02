#include "pch.h"
#include "Player/PlayerPacketAll.g.h"
#include "IncludeDbAll.h"
#include "DbPacketConversions.h"
#include "GameDataEnums.h"
#include "CObject.h"
#include "CCharacter.h"

namespace GameServer
{
	CCharacter::CCharacter(PlayerId playerId, Database::GameDB::Player::SDbCharacterUPtr upRecord) noexcept
		: CObject(GameData::EObjectType::Character, {})
		, m_playerId(playerId)
		, m_upRecord(std::move(upRecord))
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
}