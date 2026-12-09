#include "pch.h"
#include "IncludePacketAll.g.h"
#include "IServerPacketHandler.g.h"
#include "ServerPacketSend.g.h"
#include "CPlayerSessionRegistry.h"
#include "CMapManager.h"
#include "CGameServer.h"
#include "IncludeDbAll.h"
#include "GameDataEnums.h"
#include "CObject.h"
#include "CSkillManager.h"
#include "CCharacter.h"
#include "Server/GameDataAll.g.h"
#include "CSector.h"
#include "CSectorGrid.h"
#include "CPlayerContents.h"
#include "CMap.h"

namespace GameServer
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
		return player != m_players.end() && player->second && !IsWorldMovePending(playerId);
	}

	bool CPlayerContents::MovePlayerTo(PlayerId playerId, CMap &target, WorldMoveApproval &&approve)
	{
		const auto player = m_players.find(playerId);
		if (player == m_players.end() || !player->second || IsWorldMovePending(playerId))
		{
			target.CancelWorldMoveReservation();
			return false;
		}

		if (!target.QueueWorldMove(playerId, std::move(player->second), std::move(approve)))
		{
			target.CancelWorldMoveReservation();
			return false;
		}

		m_players.erase(player);
		return true;
	}
}
