#include "pch.h"
#include "IncludePacketAll.g.h"
#include "IServerPacketHandler.g.h"
#include "ServerPacketSend.g.h"
#include "GameDataEnums.h"
#include "Server/GameDataAll.g.h"
#include "CObject.h"
#include "CSector.h"
#include "CSectorGrid.h"
#include "CPlayerContents.h"
#include "CMap.h"
#include "GameServerMetrics.h"

namespace GameServer
{
	namespace
	{
		NetEntityId IssueNetEntityId() noexcept
		{
			// 허브와 맵이 같은 발급 공간을 쓰며, 고갈되면 0으로 돌아가지 않는다.
			static std::atomic<uint64> lastId{};
			auto issued = lastId.load();
			while (issued < (std::numeric_limits<uint64>::max)())
			{
				const auto nextId = issued + 1;
				if (lastId.compare_exchange_weak(issued, nextId))
				{
					return static_cast<NetEntityId>(nextId);
				}
			}

			MHLib::utils::CLogger::WriteEmergencyLogToStderr("event=net_entity_id_exhausted | 월드 객체 ID 발급 공간이 고갈됐습니다.\n");
			std::abort();
		}
	}

	CObject::CObject(GameData::EObjectType objectType, GameCoreLib::SCoord2D position) noexcept
		: m_netEntityId(IssueNetEntityId())
		, m_objectType(objectType)
		, m_position(position)
	{
		RecordObjectCreated(objectType);
	}
	
	CObject::~CObject()
	{
		RecordObjectDestroyed(m_objectType);
	}

	NetEntityId CObject::GetNetEntityId() const noexcept
	{
		return m_netEntityId;
	}

	GameData::EObjectType CObject::GetObjectType() const noexcept
	{
		return m_objectType;
	}

	GameCoreLib::SCoord2D CObject::GetPosition() const noexcept
	{
		return m_position;
	}

	void CObject::SetPosition(GameCoreLib::SCoord2D position) noexcept
	{
		m_position = position;
	}

	void CObject::StartMove(GameCoreLib::SCoord2D destination) noexcept
	{
		m_movement.SetDestination(destination);
	}

	void CObject::StopMove() noexcept
	{
		m_movement.ClearDestination();
	}

	std::optional<GameCoreLib::SCoord2D> CObject::GetDestination() const noexcept
	{
		return m_movement.GetDestination();
	}

	CMap *CObject::GetMap() const noexcept
	{
		return m_pMap;
	}

	void CObject::SetMap(CMap *pMap) noexcept
	{
		m_pMap = pMap;
	}

	void CObject::OnUpdate(double tickSeconds) noexcept
	{
		// 1. MovementComponent 업데이트 좌표 갱신
		const auto next = m_movement.Update(m_position, getMoveSpeedCmPerSecond(), tickSeconds);
		if (!next)
		{
			return;
		}

		// 2. 좌표를 확정한다.
		m_position = *next;
		m_movement.OnPositionCommitted(*next);
	}

	void CObject::notifyMoveStart(std::optional<PlayerId> excludedPlayerId) const
	{
		const auto destination = *m_movement.GetDestination();
		m_pMap->SendToPlayersInView(m_position, Game::MakePacketNotiMoveStart(static_cast<uint64>(m_netEntityId),
			GameCoreLib::RoundToCm(m_position.m_xCm), GameCoreLib::RoundToCm(m_position.m_yCm),
			GameCoreLib::RoundToCm(destination.m_xCm), GameCoreLib::RoundToCm(destination.m_yCm)), excludedPlayerId);
	}

	void CObject::notifyMoveStop(std::optional<PlayerId> excludedPlayerId) const
	{
		m_pMap->SendToPlayersInView(m_position, Game::MakePacketNotiMoveStop(static_cast<uint64>(m_netEntityId),
			GameCoreLib::RoundToCm(m_position.m_xCm), GameCoreLib::RoundToCm(m_position.m_yCm)), excludedPlayerId);
	}

	void CObject::fillSpawnData(Game::SObjectData &data) const noexcept
	{
		data.m_netEntityId = static_cast<uint64>(m_netEntityId);
		data.m_xCm = GameCoreLib::RoundToCm(m_position.m_xCm);
		data.m_yCm = GameCoreLib::RoundToCm(m_position.m_yCm);
		// 이동 중이면 받는 쪽이 목적지로 이어서 시뮬레이션한다.
		if (const auto destination = m_movement.GetDestination())
		{
			data.m_isMoving = true;
			data.m_destXCm = GameCoreLib::RoundToCm(destination->m_xCm);
			data.m_destYCm = GameCoreLib::RoundToCm(destination->m_yCm);
		}
	}
}
