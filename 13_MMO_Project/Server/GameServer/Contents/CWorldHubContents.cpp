#include "pch.h"

#include "Session/CPlayerSessionRegistry.h"
#include "Map/CMapManager.h"
#include "CGameServer.h"
#include "Object/CObject.h"
#include "Skill/CSkillManager.h"
#include "Object/CUnit.h"
#include "Object/Character/CCharacter.h"
#include "Contents/CPlayerContents.h"
#include "Contents/CWorldHubContents.h"

namespace GameServer::Contents
{
	CWorldHubContents::CWorldHubContents(CGameServer &server) noexcept
		: CPlayerContents(kInstanceId, server)
	{
	}

	CWorldHubContents::~CWorldHubContents() = default;

	void CWorldHubContents::RegisterPlayer(PlayerId playerId)
	{
		m_players.try_emplace(playerId);
	}

	void CWorldHubContents::OnPlayerDisconnected(PlayerId playerId)
	{
		const auto player = m_players.find(playerId);
		if (player == m_players.end())
		{
			return;
		}

		const auto hadCharacter = static_cast<uint32>(static_cast<bool>(player->second));
		m_players.erase(player);
		MHLib::utils::g_pLogger->WriteLog(MHLib::utils::ELogLevel::Debug, L"GameServer", 0, std::source_location::current(),
			L"event=player_disconnected player_id=%llu had_character=%u | 허브의 플레이어 상태를 정리했습니다.",
			static_cast<uint64>(playerId), hadCharacter);
	}

	bool CWorldHubContents::HasCharacter(PlayerId playerId) const noexcept
	{
		const auto player = m_players.find(playerId);
		return player != m_players.end() && player->second != nullptr;
	}

	void CWorldHubContents::AttachCharacter(PlayerId playerId, CCharacterPtr spCharacter) noexcept
	{
		const auto player = m_players.find(playerId);
		player->second = std::move(spCharacter);
		const auto &character = *player->second;
		MHLib::utils::g_pLogger->WriteLog(MHLib::utils::ELogLevel::Debug, L"GameServer", 0, std::source_location::current(),
			L"event=character_attached player_id=%llu current_hp=%u max_hp=%u attack=%u defense=%u move_speed_cm_per_second=%lld"
			L" | 허브가 초기 스탯을 복사한 캐릭터를 등록했습니다.",
			static_cast<uint64>(playerId), character.GetHp(), character.GetMaxHp(), character.GetAttack(), character.GetDefense(),
			static_cast<int64>(character.GetRecord().m_moveSpeedCmPerSecond));
	}
}