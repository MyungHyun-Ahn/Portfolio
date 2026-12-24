#include "pch.h"
#include "Object/CObject.h"
#include "Object/CUnit.h"
#include "Skill/CSkillManager.h"
#include "Object/Character/CCharacter.h"
#include "Map/CListPacketManager.h"
#include "Map/Sector/CSector.h"

namespace GameServer::Map::Sector
{
	CSector::CSector(CMap &map, SSectorCell cell)
		: m_listPacketManager(map, cell)
	{
	}

	bool CSector::EnterObject(const CObjectPtr &spObject)
	{
		if (!spObject)
		{
			return false;
		}

		m_objects.emplace(spObject->GetNetEntityId(), spObject);

		if (spObject->GetObjectType() == GameData::EObjectType::Character)
		{
			const auto playerId = static_cast<const Object::Character::CCharacter &>(*spObject).GetPlayerId();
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
			m_playerIds.erase(static_cast<const Object::Character::CCharacter &>(object).GetPlayerId());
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

	CListPacketManager &CSector::GetListPacketManager() noexcept
	{
		return m_listPacketManager;
	}
}
