#include "pch.h"
#include "IncludePacketAll.g.h"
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

	Game::SObjectDataUPtr CCharacter::MakeSpawnData() const
	{
		auto upData = std::make_unique<Game::SCharacterObjectData>();
		fillSpawnData(*upData);
		// 닉네임 데이터가 생기기 전까지는 PlayerId를 숫자 문자열로 보낸다.
		upData->m_nickname = std::to_wstring(static_cast<uint64>(m_playerId));
		return upData;
	}

	double CCharacter::getMoveSpeedCmPerSecond() const noexcept
	{
		return static_cast<double>(m_upRecord->m_moveSpeedCmPerSecond);
	}
}