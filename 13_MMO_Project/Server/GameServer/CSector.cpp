#include "pch.h"
#include "IncludePacketAll.g.h"
#include "GameDataEnums.h"
#include "IncludeDbAll.h"
#include "CObject.h"
#include "CSkillManager.h"
#include "CCharacter.h"
#include "CSector.h"

namespace GameServer
{
	bool CSector::EnterObject(const CObjectPtr &spObject)
	{
		if (!spObject)
		{
			return false;
		}

		m_objects.emplace(spObject->GetNetEntityId(), spObject);

		if (spObject->GetObjectType() == GameData::EObjectType::Character)
		{
			const auto playerId = static_cast<const CCharacter &>(*spObject).GetPlayerId();
			m_playerIds.insert(playerId);
		}

		return true;
	}

	bool CSector::LeaveObject(NetEntityId netEntityId)
	{
		const auto entry = m_objects.find(netEntityId);
		if (entry == m_objects.end())
		{
			return false;
		}

		const auto &object = *entry->second;
		if (object.GetObjectType() == GameData::EObjectType::Character)
		{
			m_playerIds.erase(static_cast<const CCharacter &>(object).GetPlayerId());
		}

		m_objects.erase(entry);
		return true;
	}

	const SectorObjectUMap &CSector::GetObjects() const noexcept
	{
		return m_objects;
	}

	const PlayerIdUSet &CSector::GetPlayerIds() const noexcept
	{
		return m_playerIds;
	}

	void CSector::AddViewer() noexcept
	{
		++m_viewerCount;
	}

	void CSector::RemoveViewer() noexcept
	{
		--m_viewerCount;
	}

	bool CSector::IsActive() const noexcept
	{
		return m_viewerCount > 0;
	}
}
