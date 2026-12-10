#include "pch.h"
#include "IncludePacketAll.g.h"
#include "IServerPacketHandler.g.h"
#include "IncludeDbAll.h"
#include "GameDataEnums.h"
#include "Server/GameDataAll.g.h"
#include "CObject.h"
#include "CMonster.h"
#include "CSector.h"
#include "CSectorGrid.h"
#include "CPlayerContents.h"
#include "CMap.h"
#include "CTriggerComponent.h"

namespace GameServer
{
	CTriggerComponent::CTriggerComponent(ITriggerHandler &handler) noexcept
		: m_handler(handler)
	{
	}

	void CTriggerComponent::SetArea(const GameCoreLib::SHitArea &area) noexcept
	{
		m_area = area;
	}

	void CTriggerComponent::Update(const CMap &map)
	{
		// 1. 후보를 찾을 사각형을 정한다. 모양을 감싸는 사각형을 가장 큰 몸 반지름만큼 사방으로 넓힌다.
		//    - 판정은 몸 기준이다. 몬스터 중심이 모양 밖이어도 몸(반지름 r의 원)이 걸치면 겹친다.
		//      그래서 겹칠 수 있는 몬스터의 중심은 모양에서 r만큼 바깥까지 있을 수 있다.
		//    - 섹터 등록은 중심 기준이다. 몸이 두 섹터에 걸쳐도 중심이 있는 섹터 하나에만 들어 있다.
		//    - 모양이 섹터 경계 가까이 있으면, 몸만 걸친 몬스터의 중심이 옆 섹터에 있을 수 있다.
		//      모양만 감싼 사각형으로 섹터를 고르면 그 옆 섹터를 돌지 않아 판정해 보지도 못하고 놓친다.
		//    - 넓힌 사각형은 "중심이 이 안에 있어야 몸이 모양에 닿을 수 있는 영역"이다. 이 사각형이 닿는 섹터만 돌면 빠짐없이 찾는다.
		//      몬스터마다 몸 크기가 달라서 Monster 표의 가장 큰 값으로 넓힌다. 작은 몬스터에는 조금 넉넉할 뿐 틀리지 않는다.
		//    - 경계에서 r보다 멀리 있는 모양은 넓혀도 같은 섹터만 돈다. 경계 가까이 있을 때만 옆 섹터가 더해진다.
		//    즉발 NonTarget은 시전자의 시야 섹터 전체를 돌고, 시야 밖 몬스터는 규칙상 맞지 않으므로 넓히지 않는다.
		//    트리거는 시전자와 무관하게 판정하고 모양이 닿는 섹터만 고르므로 넓혀야 한다.
		//    투사체의 굵기는 모양(캡슐)에 이미 들어 있다. 여기서 더하는 것은 대상의 몸 반지름뿐이다.
		GameCoreLib::SCoord2D min;
		GameCoreLib::SCoord2D max;
		GameCoreLib::GetHitAreaBounds(m_area, min, max);
		const double marginCm = static_cast<double>(GameData::Server::Monster::CMonsterTable::GetMaxHitRadiusCm());
		min = {min.m_xCm - marginCm, min.m_yCm - marginCm};
		max = {max.m_xCm + marginCm, max.m_yCm + marginCm};

		// 2. 사각형이 닿는 섹터에서 살아 있고 몸이 모양에 걸치는 몬스터의 ID를 순회 순서대로 모아 새 목록으로 삼는다.
		//    도는 동안에는 알리지 않는다. 알림 안에서 대상을 맵에서 빼면 섹터 순회가 깨진다.
		NetEntityIdVec previous = std::move(m_overlaps);
		m_overlaps.clear();
		map.ForEachObjectInBounds(min, max, [this](const CObject &object)
		{
			if (object.GetObjectType() != GameData::EObjectType::Monster)
			{
				return true;
			}

			const auto &monster = static_cast<const CMonster &>(object);
			if (monster.IsDead() || !GameCoreLib::IsInHitArea(m_area, monster.GetPosition(), static_cast<double>(monster.GetHitRadiusCm())))
			{
				return true;
			}
			m_overlaps.push_back(monster.GetNetEntityId());
			return true;
		});

		// 3. 새 목록을 먼저 들고 알린다. 받는 쪽이 GetOverlaps를 읽으면 이번 결과를 본다.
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
