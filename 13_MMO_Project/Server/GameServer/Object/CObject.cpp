#include "pch.h"
#include "Object/CObject.h"
#include "Map/CListPacketManager.h"
#include "Map/Sector/CSector.h"
#include "Map/Sector/CSectorGrid.h"
#include "Contents/CPlayerContents.h"
#include "Map/CMap.h"
#include "Metrics/GameServerMetrics.h"

namespace GameServer::Object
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

	CObject::CObject(GameData::EObjectType objectType, GameCoreLib::Geometry::SCoord2D position) noexcept
		: m_netEntityId(IssueNetEntityId())
		, m_objectType(objectType)
		, m_position(position)
	{
		Metrics::RecordObjectCreated(objectType);
	}
	
	CObject::~CObject()
	{
		Metrics::RecordObjectDestroyed(m_objectType);
	}

	NetEntityId CObject::GetNetEntityId() const noexcept
	{
		return m_netEntityId;
	}

	GameData::EObjectType CObject::GetObjectType() const noexcept
	{
		return m_objectType;
	}

	GameCoreLib::Geometry::SCoord2D CObject::GetPosition() const noexcept
	{
		return m_position;
	}

	void CObject::SetPosition(GameCoreLib::Geometry::SCoord2D position) noexcept
	{
		m_position = position;
	}

	uint32 CObject::GetBodyRadiusCm() const noexcept
	{
		return 0;
	}

	bool CObject::CanBeDetected() const noexcept
	{
		return false;
	}

	void CObject::StartMove(GameCoreLib::Geometry::SCoord2D destination) noexcept
	{
		m_movement.SetDestination(destination);
	}

	void CObject::StartMoveVia(GameCoreLib::Geometry::SCoord2D via, GameCoreLib::Geometry::SCoord2D destination) noexcept
	{
		m_movement.SetDestinationVia(m_position, via, destination);
	}

	void CObject::StopMove() noexcept
	{
		m_movement.ClearDestination();
	}

	std::optional<GameCoreLib::Geometry::SCoord2D> CObject::GetDestination() const noexcept
	{
		return m_movement.GetDestination();
	}

	Map::CMap *CObject::GetMap() const noexcept
	{
		return m_pMap;
	}

	void CObject::SetMap(Map::CMap *pMap) noexcept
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

	const GameCoreLib::Movement::CMovementComponent &CObject::getMovement() const noexcept
	{
		return m_movement;
	}

	void CObject::notifyMoveStart(GameCoreLib::Geometry::SCoord2D start, GameCoreLib::Geometry::SCoord2D destination) const
	{
		Game::SMoveStartData moveStart;
		moveStart.m_netEntityId = static_cast<uint64>(m_netEntityId);
		moveStart.m_startXCm = GameCoreLib::Geometry::RoundToCm(start.m_xCm);
		moveStart.m_startYCm = GameCoreLib::Geometry::RoundToCm(start.m_yCm);
		moveStart.m_destXCm = GameCoreLib::Geometry::RoundToCm(destination.m_xCm);
		moveStart.m_destYCm = GameCoreLib::Geometry::RoundToCm(destination.m_yCm);
		m_pMap->GetListPacketManager(m_position).AddMoveStart(moveStart);
	}

	void CObject::notifyMoveStop(std::optional<PlayerId> excludedPlayerId) const
	{
		m_pMap->SendToPlayersInView(m_position, Game::MakePacketNotiMoveStop(static_cast<uint64>(m_netEntityId),
			GameCoreLib::Geometry::RoundToCm(m_position.m_xCm), GameCoreLib::Geometry::RoundToCm(m_position.m_yCm)), excludedPlayerId);
	}

	void CObject::fillSpawnData(Game::SObjectData &data) const noexcept
	{
		data.m_netEntityId = static_cast<uint64>(m_netEntityId);
		data.m_xCm = GameCoreLib::Geometry::RoundToCm(m_position.m_xCm);
		data.m_yCm = GameCoreLib::Geometry::RoundToCm(m_position.m_yCm);
		// 이동 중이면 받는 쪽이 목적지로 이어서 시뮬레이션한다.
		if (const auto destination = m_movement.GetDestination())
		{
			data.m_isMoving = true;
			data.m_destXCm = GameCoreLib::Geometry::RoundToCm(destination->m_xCm);
			data.m_destYCm = GameCoreLib::Geometry::RoundToCm(destination->m_yCm);
		}
	}
}
