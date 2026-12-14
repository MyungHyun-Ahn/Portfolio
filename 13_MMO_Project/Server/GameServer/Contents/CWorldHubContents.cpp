#include "pch.h"

#include "Session/CPlayerSessionRegistry.h"
#include "Map/CMapManager.h"
#include "CGameServer.h"
#include "Object/CObject.h"
#include "Skill/CSkillManager.h"
#include "Object/Character/CCharacter.h"
#include "Contents/CPlayerContents.h"
#include "Contents/CWorldHubContents.h"

namespace GameServer::Contents
{
	CWorldHubContents::CWorldHubContents(CGameServer &server, Map::CMapManager &mapManager) noexcept
		: CPlayerContents(kInstanceId, server)
		, m_mapManager(mapManager)
	{
	}

	CWorldHubContents::~CWorldHubContents() = default;

	void CWorldHubContents::OnUpdate(std::chrono::milliseconds frameInterval)
	{
		CPlayerContents::OnUpdate(frameInterval);

		// 체크된 맵을 정리한다.
		m_mapManager.ReapRetiredMaps();
	}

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

	bool CWorldHubContents::AttachCharacter(PlayerId playerId, CCharacterPtr spCharacter) noexcept
	{
		const auto player = m_players.find(playerId);
		if (player == m_players.end() || player->second || !spCharacter)
		{
			return false;
		}

		player->second = std::move(spCharacter);
		const auto &record = player->second->GetRecord();
		MHLib::utils::g_pLogger->WriteLog(MHLib::utils::ELogLevel::Debug, L"GameServer", 0, std::source_location::current(),
			L"event=character_attached player_id=%llu current_hp=%lld max_hp=%lld attack=%lld defense=%lld move_speed_cm_per_second=%lld"
			L" | 허브가 초기 스탯을 복사한 캐릭터를 등록했습니다.",
			static_cast<uint64>(playerId), static_cast<int64>(record.m_currentHp), static_cast<int64>(record.m_maxHp),
			static_cast<int64>(record.m_attack), static_cast<int64>(record.m_defense),
			static_cast<int64>(record.m_moveSpeedCmPerSecond));
		return true;
	}
}