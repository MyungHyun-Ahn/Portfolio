#include "pch.h"
#include "MHLib/serialization/ISerializable.h"
#include "Player/PlayerPacketAll.g.h"
#include "IncludeDbAll.h"
#include "DbPacketConversions.h"
#include "CCharacter.h"

namespace GameServer
{
	CCharacter::CCharacter(Database::GameDB::Player::SDbCharacterUPtr upRecord) noexcept
		: m_upRecord(std::move(upRecord))
	{
	}

	CCharacter::~CCharacter() = default;

	Game::SCharacterData CCharacter::GetCharacterData() const noexcept
	{
		return Database::GameDB::Player::ToCharacterData(*m_upRecord);
	}
}