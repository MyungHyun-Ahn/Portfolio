#include "pch.h"
#include "Object/CObject.h"
#include "Skill/CSkillManager.h"
#include "Object/CUnit.h"
#include "Object/Monster/CMonsterAI.h"
#include "Object/Monster/CMonster.h"
#include "Map/Spawner/CSpawner.h"
#include "Map/CListPacketManager.h"
#include "Map/Sector/CSector.h"
#include "Map/Sector/CSectorGrid.h"
#include "Contents/CPlayerContents.h"
#include "Map/CMap.h"

namespace GameServer::Object::Monster
{
	CMonster::CMonster(uint32 monsterId, GameCoreLib::Geometry::SCoord2D position, Map::Spawner::CSpawner *pSpawner) noexcept
		: CMonster(*GameData::Server::Monster::CMonsterTable::Find(monsterId), position, pSpawner)
	{
	}

	CMonster::CMonster(const GameData::Server::Monster::SMonsterRow &data, GameCoreLib::Geometry::SCoord2D position,
		Map::Spawner::CSpawner *pSpawner) noexcept
		: CUnit(GameData::EObjectType::Monster, position, data.GetMaxHp(), data.GetMaxHp(), data.GetAttack(), data.GetDefense())
		, m_pData(&data)
		, m_pSpawner(pSpawner)
		, m_ai(*this, data)
	{
	}

	CMonster::~CMonster() = default;

	uint32 CMonster::GetMonsterId() const noexcept
	{
		return m_pData->GetMonsterId();
	}

	Map::Spawner::CSpawner *CMonster::GetSpawner() const noexcept
	{
		return m_pSpawner;
	}

	uint32 CMonster::GetBodyRadiusCm() const noexcept
	{
		return m_pData->GetHitRadiusCm();
	}

	CMonsterAI &CMonster::GetAI() noexcept
	{
		return m_ai;
	}

	GameCoreLib::Geometry::SCoord2D CMonster::GetFacing() const noexcept
	{
		return m_facing;
	}

	bool CMonster::WalkTo(GameCoreLib::Geometry::SCoord2D destination)
	{
		// 걷는 중의 좌표는 실수라 반올림하면 땅 밖일 수 있다. 땅 위의 점으로 옮긴 자리에서 길을 찾고, 그 자리를 거쳐 출발한다.
		const auto &navMesh = GetMap()->GetNavMesh();
		const auto start = navMesh.ProjectPoint(GetPosition());
		auto path = navMesh.FindPath(start, destination);
		if (path.empty())
		{
			return false;
		}

		m_remainingPath = std::move(path);
		startNextSegment(start);
		return true;
	}

	void CMonster::StopWalk()
	{
		// 남은 길을 두면 다음 프레임에 ContinueWalk가 다시 걷게 한다.
		m_remainingPath.clear();
		CUnit::StopWalk();
	}

	void CMonster::ContinueWalk(double tickSeconds)
	{
		// 한 스텝에 모서리를 여러 개 지날 수도 있으므로 닿지 못하는 점이 나올 때까지 잇는다.
		while (!m_remainingPath.empty() && reachesSegmentEnd(tickSeconds))
		{
			startNextSegment(GetDestination().value_or(GetPosition()));
		}
	}

	bool CMonster::IsArriving(double tickSeconds) const noexcept
	{
		return GetDestination() && m_remainingPath.empty() && reachesSegmentEnd(tickSeconds);
	}

	void CMonster::OnUpdate(double tickSeconds) noexcept
	{
		if (!GetDestination())
		{
			return;
		}

		const auto oldPosition = GetPosition();
		CObject::OnUpdate(tickSeconds);
		GetMap()->UpdateObjectSector(*this, oldPosition);

		// 도착은 통지하지 않는다. 받는 쪽도 시작점·목적지·속도로 같은 곳에서 멈춘다.
		if (!GetDestination())
		{
			const auto position = GetPosition();
			MHLib::utils::g_pLogger->WriteLog(MHLib::utils::ELogLevel::Debug, L"GameServer", 0, std::source_location::current(),
				L"event=monster_arrived monster_id=%u net_entity_id=%llu x_cm=%d y_cm=%d | 몬스터가 목적지에 도착했습니다.",
				GetMonsterId(), static_cast<uint64>(GetNetEntityId()),
				GameCoreLib::Geometry::RoundToCm(position.m_xCm), GameCoreLib::Geometry::RoundToCm(position.m_yCm));
			m_ai.OnArrived();
		}
	}

	bool CMonster::reachesSegmentEnd(double tickSeconds) const noexcept
	{
		const auto segmentEnd = GetDestination().value_or(GetPosition());
		return getMovement().GetDistanceToVia(GetPosition(), segmentEnd) <= getMoveSpeedCmPerSecond() * tickSeconds;
	}

	void CMonster::startNextSegment(GameCoreLib::Geometry::SCoord2D start)
	{
		const auto next = m_remainingPath.front();
		m_remainingPath.erase(m_remainingPath.begin());
		StartMoveVia(start, next);
		notifyMoveStart(start, next);
		m_facing = GameCoreLib::Geometry::FindDirection(start, next).value_or(m_facing);
	}

	void CMonster::OnDamaged(const CUnit &attacker)
	{
		m_ai.OnDamaged(attacker);
	}

	void CMonster::OnDeath()
	{
		MHLib::utils::g_pLogger->WriteLog(MHLib::utils::ELogLevel::Debug, L"GameServer", 0, std::source_location::current(),
			L"event=monster_died monster_id=%u net_entity_id=%llu | 몬스터가 죽었습니다.", GetMonsterId(), static_cast<uint64>(GetNetEntityId()));

		// 스포너가 낸 몬스터가 아니면 다시 나오지 않는다.
		if (m_pSpawner != nullptr)
		{
			m_pSpawner->EnqueueRespawn(GetMonsterId(), std::chrono::steady_clock::now());
		}
	}

	GameData::EObjectType CMonster::GetEnemyType() const noexcept
	{
		return GameData::EObjectType::Character;
	}

	std::optional<PlayerId> CMonster::GetSelfPlayerId() const noexcept
	{
		return std::nullopt;
	}

	uint32 CMonster::GetSkillRangeToleranceCm() const noexcept
	{
		return 0;
	}

	bool CMonster::OnSkillResult(GameData::EResultCode result, const Game::SReqSkill &request)
	{
		if (result == GameData::EResultCode::Success)
		{
			const auto aim = GameCoreLib::Geometry::ToCoord2D({request.m_aimXCm, request.m_aimYCm});
			m_facing = GameCoreLib::Geometry::FindDirection(GetPosition(), aim).value_or(m_facing);
			m_ai.OnSkillUsed();
		}
		return true;
	}

	Game::SObjectDataUPtr CMonster::MakeSpawnData() const
	{
		auto upData = std::make_unique<Game::SMonsterObjectData>();
		fillSpawnData(*upData);
		upData->m_monsterId = m_pData->GetMonsterId();
		upData->m_hp = GetHp();
		upData->m_maxHp = GetMaxHp();
		return upData;
	}

	double CMonster::getMoveSpeedCmPerSecond() const noexcept
	{
		return static_cast<double>(m_pData->GetMoveSpeedCmPerSec());
	}
}
