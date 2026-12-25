#include "pch.h"
#include "Object/CObject.h"
#include "Skill/CSkillManager.h"
#include "Object/CUnit.h"
#include "Object/Monster/CMonsterAI.h"
#include "Object/Monster/CMonster.h"
#include "Map/CListPacketManager.h"
#include "Map/Sector/CSector.h"
#include "Map/Sector/CSectorGrid.h"
#include "Contents/CPlayerContents.h"
#include "Map/CMap.h"

namespace GameServer::Object::Monster
{
	CMonsterAI::CMonsterAI(CMonster &owner, const GameData::Server::Monster::SMonsterRow &data)
		: m_owner(owner)
		, m_data(data)
	{
		// 첫 판단 시각을 행동 간격 안에서 무작위로 정한다. 함께 나온 무리가 계속 같은 프레임에 판단하지 않게 한다.
		const auto intervalMs = static_cast<int32>(GameData::Server::Global::CGlobalKeyTable::GetMonsterActionIntervalMs());
		m_nextActionAt = std::chrono::steady_clock::now() + std::chrono::milliseconds(GameCoreLib::Math::RandomInt(0, intervalMs));
	}

	TimePoint CMonsterAI::GetNextActionAt() const noexcept
	{
		return m_nextActionAt;
	}

	void CMonsterAI::UpdateState()
	{
		const std::chrono::milliseconds interval(GameData::Server::Global::CGlobalKeyTable::GetMonsterActionIntervalMs());
		m_nextActionAt = std::chrono::steady_clock::now() + interval;

		switch (m_state)
		{
		case EMonsterState::Idle:
			updateIdle();
			break;
		case EMonsterState::Chase:
			updateChase();
			break;
		}
	}

	void CMonsterAI::OnDamaged(const CUnit &attacker)
	{
		// 여기서는 대상과 스킬만 정하므로 한 프레임의 행동 수에 세지 않는다. 그다음 행동은 UpdateState()의 차례를 기다린다.
		if (m_state == EMonsterState::Idle)
		{
			startChase(attacker.GetNetEntityId());
		}
	}

	void CMonsterAI::updateIdle()
	{
		const auto playerId = findNearestPlayer();
		if (playerId)
		{
			startChase(*playerId);
		}
	}

	void CMonsterAI::updateChase()
	{
		// 대상을 잃었으면 인식 범위에서 다시 찾고, 없으면 그 자리에서 대기로 돌아간다.
		if (findTarget() == nullptr)
		{
			const auto playerId = findNearestPlayer();
			if (playerId)
			{
				startChase(*playerId);
			}
			else
			{
				startIdle();
			}
			return;
		}

		// TODO: 뽑아 둔 스킬이 닿는 거리까지 걷는다.
	}

	void CMonsterAI::startIdle()
	{
		m_state = EMonsterState::Idle;
		MHLib::utils::g_pLogger->WriteLog(MHLib::utils::ELogLevel::Debug, L"GameServer", 0, std::source_location::current(),
			L"event=monster_idle monster_id=%u net_entity_id=%llu | 몬스터가 대상을 잃고 대기합니다.",
			m_data.GetMonsterId(), static_cast<uint64>(m_owner.GetNetEntityId()));
	}

	void CMonsterAI::startChase(NetEntityId targetId)
	{
		m_state = EMonsterState::Chase;
		m_targetId = targetId;
		m_pSkill = pickSkill();
		m_nextActionAt = std::chrono::steady_clock::now();
		MHLib::utils::g_pLogger->WriteLog(MHLib::utils::ELogLevel::Debug, L"GameServer", 0, std::source_location::current(),
			L"event=monster_chase monster_id=%u net_entity_id=%llu target_id=%llu skill_id=%u | 몬스터가 추적을 시작합니다.",
			m_data.GetMonsterId(), static_cast<uint64>(m_owner.GetNetEntityId()), static_cast<uint64>(targetId), m_pSkill->GetSkillId());
	}

	const CUnit *CMonsterAI::findTarget() const
	{
		// 대상은 언제나 플레이어의 캐릭터이므로 CUnit이다. 인식은 캐릭터만 찾고, 몬스터를 때릴 수 있는 것도 캐릭터뿐이다.
		const auto *const pTarget = static_cast<const CUnit *>(m_owner.GetMap()->FindObject(m_targetId));
		if (pTarget == nullptr || pTarget->IsDead())
		{
			return nullptr;
		}
		return pTarget;
	}

	std::optional<NetEntityId> CMonsterAI::findNearestPlayer() const
	{
		const auto position = m_owner.GetPosition();
		const auto detectArea = GameCoreLib::Geometry::MakeCircle(position, static_cast<double>(m_data.GetDetectRangeCm()));

		std::optional<NetEntityId> nearestId;
		double nearestCm = 0.0;
		m_owner.GetMap()->ForEachObjectInArea(detectArea, GameData::EObjectType::Character,
			[position, &nearestId, &nearestCm](const CObject &player)
			{
				const double distanceCm = GameCoreLib::Geometry::GetDistance(position, player.GetPosition());
				if (!nearestId || distanceCm < nearestCm)
				{
					nearestId = player.GetNetEntityId();
					nearestCm = distanceCm;
				}
				return true;
			});
		return nearestId;
	}

	const GameData::Server::Skill::SSkillRow *CMonsterAI::pickSkill() const
	{
		// 모든 몬스터에 비중이 1 이상인 스킬이 하나 이상 있는 것은 테이블 검증이 확인했다.
		const auto &skillSelector = *GameData::Server::Monster::CMonsterSkillTable::FindSkillSelector(m_data.GetMonsterId());
		return GameData::Server::Skill::CSkillTable::Find(skillSelector.SelectKey());
	}
}
