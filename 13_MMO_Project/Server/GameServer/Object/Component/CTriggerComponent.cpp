#include "pch.h"
#include "Object/CObject.h"
#include "Map/CListPacketManager.h"
#include "Map/Sector/CSector.h"
#include "Map/Sector/CSectorGrid.h"
#include "Contents/CPlayerContents.h"
#include "Map/CMap.h"
#include "Object/Component/CTriggerComponent.h"

namespace GameServer::Object::Component
{
	CTriggerComponent::CTriggerComponent(ITriggerHandler &handler, GameData::EObjectType targetType) noexcept
		: m_handler(handler)
		, m_targetType(targetType)
	{
	}

	void CTriggerComponent::SetArea(const GameCoreLib::Geometry::SShape &area) noexcept
	{
		m_area = area;
	}

	void CTriggerComponent::Update(const Map::CMap &map)
	{
		// 1. 모양에 몸이 걸치는 대상의 ID를 순회 순서대로 모아 새 목록으로 삼는다(CMap::ForEachObjectInArea).
		//    도는 동안에는 알리지 않는다. 알림 안에서 대상을 맵에서 빼면 섹터 순회가 깨진다.
		//    즉발 NonTarget(CSkillManager::findAreaTargets)도 같은 질의를 쓴다. 둘 다 시전자의 시야로 자르지 않는다.
		NetEntityIdVec previous = std::move(m_overlaps);
		m_overlaps.clear();
		map.ForEachObjectInArea(m_area, m_targetType, [this](const CObject &object)
		{
			m_overlaps.push_back(object.GetNetEntityId());
			return true;
		});

		// 2. 새 목록을 먼저 들고 알린다. 받는 쪽이 GetOverlaps를 읽으면 이번 결과를 본다.
		//    목록이 수십 개 이하라 선형으로 찾는다.
		for (const NetEntityId targetId : previous)
		{
			if (std::find(m_overlaps.begin(), m_overlaps.end(), targetId) == m_overlaps.end())
			{
				m_handler.OnTriggerExit(targetId);
			}
		}
		for (const NetEntityId targetId : m_overlaps)
		{
			if (std::find(previous.begin(), previous.end(), targetId) == previous.end())
			{
				m_handler.OnTriggerEnter(targetId);
			}
		}
	}

	const NetEntityIdVec &CTriggerComponent::GetOverlaps() const noexcept
	{
		return m_overlaps;
	}
}
