#include "pch.h"
#include "GameDataEnums.h"
#include "CObject.h"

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
	}
	
	CObject::~CObject() = default;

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

	void CObject::OnUpdate(double) noexcept
	{
	}
}
