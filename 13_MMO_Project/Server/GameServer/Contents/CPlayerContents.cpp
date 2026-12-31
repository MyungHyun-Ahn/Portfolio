#include "pch.h"
#include "Session/CPlayerSessionRegistry.h"
#include "Map/CMapManager.h"
#include "CGameServer.h"
#include "Object/CObject.h"
#include "Skill/CSkillManager.h"
#include "Object/CUnit.h"
#include "Object/Character/CCharacter.h"
#include "Map/CListPacketManager.h"
#include "Map/Sector/CSector.h"
#include "Map/Sector/CSectorGrid.h"
#include "Contents/CPlayerContents.h"
#include "Map/CMap.h"

namespace GameServer::Contents
{
	CPlayerContents::CPlayerContents(ContentsRuntimeLib::ContentsInstanceId instanceId, CGameServer &server) noexcept
		: IContents(instanceId)
		, m_server(server)
	{
	}

	CPlayerContents::~CPlayerContents() = default;

	void CPlayerContents::OnUpdate(std::chrono::milliseconds)
	{
		for (auto player = m_players.begin(); player != m_players.end();)
		{
			// 인계에서 현재 플레이어를 분리할 수 있으므로 순회 위치를 먼저 전진시킨다.
			const auto playerId = (player++)->first;
			m_server.DrainPlayerPackets(playerId);
		}
	}

	bool CPlayerContents::IsWorldMovePending(PlayerId) const noexcept
	{
		return false;
	}

	bool CPlayerContents::CanMovePlayer(PlayerId playerId) const noexcept
	{
		const auto player = m_players.find(playerId);
		return player != m_players.end() && player->second && !player->second->IsDead() && !IsWorldMovePending(playerId);
	}

	bool CPlayerContents::MovePlayerTo(PlayerId playerId, Map::CMap &target, WorldMoveApproval &&approve)
	{
		// 호출자가 같은 워커에서 CanMovePlayer로 확인한 플레이어다. 명단에 있고 캐릭터가 살아 있으며 입장 대기 중이 아니다.
		const auto player = m_players.find(playerId);
		if (!target.QueueWorldMove(playerId, std::move(player->second), std::move(approve)))
		{
			target.CancelWorldMoveReservation();
			return false;
		}

		m_players.erase(player);
		return true;
	}
}
