#include "pch.h"
#include "Object/CObject.h"
#include "Skill/CSkillManager.h"
#include "Object/CUnit.h"
#include "Object/Character/CCharacter.h"
#include "Map/CListPacketManager.h"
#include "Map/Sector/CSector.h"
#include "Map/Sector/CSectorGrid.h"
#include "Contents/CPlayerContents.h"
#include "Map/CMap.h"

namespace GameServer::Object::Character
{
	CCharacter::CCharacter(PlayerId playerId, Database::GameDB::Player::SDbCharacterUPtr upRecord) noexcept
		: CUnit(GameData::EObjectType::Character, {}, static_cast<uint32>(upRecord->m_currentHp), static_cast<uint32>(upRecord->m_maxHp),
			static_cast<uint32>(upRecord->m_attack), static_cast<uint32>(upRecord->m_defense))
		, m_playerId(playerId)
		, m_upRecord(std::move(upRecord))
	{
	}

	CCharacter::~CCharacter() = default;

	PlayerId CCharacter::GetPlayerId() const noexcept
	{
		return m_playerId;
	}

	Game::SCharacterData CCharacter::GetCharacterData() const noexcept
	{
		return Database::GameDB::Player::ToCharacterData(*m_upRecord);
	}

	const Database::GameDB::Player::SDbCharacter &CCharacter::GetRecord() const noexcept
	{
		return *m_upRecord;
	}

	uint32 CCharacter::GetBodyRadiusCm() const noexcept
	{
		return GameData::Server::Player::CCharacterBaseStatsTable::FindDefault()->GetBodyRadiusCm();
	}

	void CCharacter::OnDeath()
	{
		MHLib::utils::g_pLogger->WriteLog(MHLib::utils::ELogLevel::Debug, L"GameServer", 0, std::source_location::current(),
			L"event=character_died player_id=%llu net_entity_id=%llu | 캐릭터가 죽었습니다.",
			static_cast<uint64>(m_playerId), static_cast<uint64>(GetNetEntityId()));

		m_diedAt = std::chrono::steady_clock::now();
		StopWalk();
		GetSkillManager().CancelCast();
		// 쓰던 스킬의 이동 잠금도 끝낸다. 제자리에서 바로 부활하면 남은 잠금 때문에 첫 이동이 거절된다.
		UnlockMove();
	}

	void CCharacter::Revive()
	{
		RestoreHp(GetMaxHp());
		MHLib::utils::g_pLogger->WriteLog(MHLib::utils::ELogLevel::Debug, L"GameServer", 0, std::source_location::current(),
			L"event=character_revived player_id=%llu net_entity_id=%llu | 캐릭터가 부활했습니다.",
			static_cast<uint64>(m_playerId), static_cast<uint64>(GetNetEntityId()));
	}

	void CCharacter::ReviveAtSpawn()
	{
		// 살린 뒤에 옮긴다. 옮긴 자리에서 보내는 스폰 통지가 가득 찬 체력을 담는다.
		Revive();
		GetMap()->MoveToSpawn(*this);
	}

	bool CCharacter::IsReviveDelayOver() const noexcept
	{
		const std::chrono::seconds reviveDelay(GameData::Server::Global::CGlobalKeyTable::GetReviveDelaySeconds());
		return std::chrono::steady_clock::now() >= m_diedAt + reviveDelay;
	}

	GameData::EObjectType CCharacter::GetEnemyType() const noexcept
	{
		return GameData::EObjectType::Monster;
	}

	std::optional<PlayerId> CCharacter::GetSelfPlayerId() const noexcept
	{
		return m_playerId;
	}

	uint32 CCharacter::GetSkillRangeToleranceCm() const noexcept
	{
		return GameData::Server::GameCheck::CGameCheckKeyTable::GetSkillRangeToleranceCm();
	}

	bool CCharacter::OnSkillResult(GameData::EResultCode result, const Game::SReqSkill &request)
	{
		auto &map = *GetMap();
		if (result != GameData::EResultCode::Success)
		{
			return map.SendToPlayer(m_playerId, Game::MakePacketResSkill(result, request.m_requestId, request.m_skillId, 0, 0));
		}

		// 서버 좌표를 반올림만 하면 벽 안일 수 있으므로 땅 위의 점을 골라 보낸다.
		// 이동 잠금이 있는 스킬이면 클라이언트는 이 좌표에 캐릭터를 세우고, 잠금이 끝나면 여기서 다시 출발한다.
		const auto standing = GameCoreLib::Geometry::RoundToCm(map.GetNavMesh().ProjectPoint(GetPosition()));
		return map.SendToPlayer(m_playerId, Game::MakePacketResSkill(result, request.m_requestId, request.m_skillId,
			standing.m_xCm, standing.m_yCm));
	}

	bool CCharacter::HandleReqMoveStart(const Game::SReqMoveStart &request)
	{
		// 입장 대기 중에는 움직일 수 없다. 클라이언트는 입장 완료 전에 입력을 잠그므로 잘못된 요청이다.
		if (GetMap() == nullptr)
		{
			return false;
		}
		auto &map = *GetMap();

		// 죽은 것을 알기 전에 보낸 요청이다.
		if (IsDead())
		{
			return map.SendToPlayer(m_playerId, Game::MakePacketResMoveStart(GameData::EResultCode::Rejected));
		}

		// 이동 잠금 중이면 거절한다. 클라이언트는 스킬 요청을 보낸 때부터, 서버는 승인한 때부터 잠금을 잰다. 그 차이만큼은 봐준다.
		const std::chrono::milliseconds lockTolerance{GameData::Server::GameCheck::CGameCheckKeyTable::GetSkillMoveLockToleranceMs()};
		const auto now = std::chrono::steady_clock::now();
		if (now + lockTolerance < GetMoveLockedUntil())
		{
			// 드물게만 생기므로 부하 시험에서도 보이도록 Info로 남긴다. 남은 잠금 - 허용 오차가 스킬과 이동 요청의 도착 간격 차이다.
			MHLib::utils::g_pLogger->WriteLog(MHLib::utils::ELogLevel::Info, L"GameServer", 0, std::source_location::current(),
				L"event=move_start_rejected reason=move_locked player_id=%llu instance_id=%llu remaining_lock_ms=%lld tolerance_ms=%lld"
				L" | 이동 잠금 중인 이동 시작 요청을 거절했습니다.",
				static_cast<uint64>(m_playerId), static_cast<uint64>(map.GetInstanceId()),
				static_cast<int64>(std::chrono::duration_cast<std::chrono::milliseconds>(GetMoveLockedUntil() - now).count()),
				static_cast<int64>(lockTolerance.count()));

			// 클라이언트는 요청을 보내면서 이미 걷기 시작했다. 서버가 서 있는 자리를 응답보다 먼저 알려 그 자리로 돌아오게 한다.
			if (!sendMoveSync())
			{
				return false;
			}

			return map.SendToPlayer(m_playerId, Game::MakePacketResMoveStart(GameData::EResultCode::Rejected));
		}

		// 1. 출발할 자리를 정한다. 클라이언트가 방향을 바꾼 자리(client)까지 서버도 갈 수 있으면 거기이고, 갈 수 없으면 서버 좌표다.
		const auto &navMesh = map.GetNavMesh();
		const auto client = GameCoreLib::Geometry::ToCoord2D({request.m_clientXCm, request.m_clientYCm});
		const auto destination = GameCoreLib::Geometry::ToCoord2D({request.m_destXCm, request.m_destYCm});
		const bool canReachClient = canReach(client);
		const auto start = canReachClient ? client : navMesh.ProjectPoint(GetPosition());

		// 2. 거기서 목적지까지 직선이 막히지 않는지 본다. 맵 밖의 목적지도 막힌 것으로 나온다.
		const bool isBlocked = navMesh.Raycast(start, destination);

		// 3. 클라이언트가 온 길이나 갈 길을 받아들일 수 없으면 서버 좌표에 세우고 그 좌표를 응답보다 먼저 보낸다.
		//    주변에도 정지를 알려 남은 거쳐 갈 점을 버리게 한다. 요청자는 보정을 받으므로 뺀다.
		if (!canReachClient || isBlocked)
		{
			StopWalk();
			if (!sendMoveSync())
			{
				return false;
			}
		}
		if (isBlocked)
		{
			// 정상 클라이언트는 길을 찾아서 요청하므로 드물다. 부하 시험에서도 보이도록 Info로 남긴다.
			MHLib::utils::g_pLogger->WriteLog(MHLib::utils::ELogLevel::Info, L"GameServer", 0, std::source_location::current(),
				L"event=move_start_rejected reason=blocked player_id=%llu instance_id=%llu x_cm=%d y_cm=%d client_x_cm=%d client_y_cm=%d"
				L" dest_x_cm=%d dest_y_cm=%d | 걸어갈 수 없는 이동 시작 요청을 거절했습니다.",
				static_cast<uint64>(m_playerId), static_cast<uint64>(map.GetInstanceId()),
				GameCoreLib::Geometry::RoundToCm(GetPosition().m_xCm), GameCoreLib::Geometry::RoundToCm(GetPosition().m_yCm),
				request.m_clientXCm, request.m_clientYCm, request.m_destXCm, request.m_destYCm);
			return map.SendToPlayer(m_playerId, Game::MakePacketResMoveStart(GameData::EResultCode::Rejected));
		}

		// 4. start를 거쳐 목적지로 출발하고 요청자에게 응답을 보낸다.
		StartMoveVia(start, destination);
		if (!map.SendToPlayer(m_playerId, Game::MakePacketResMoveStart(GameData::EResultCode::Success)))
		{
			return false;
		}

		// 5. 주변 플레이어에게 시작점과 목적지를 알린다. 맵이 같은 섹터의 이동 시작과 모아서 보낸다.
		notifyMoveStart(start, destination);
		return true;
	}

	bool CCharacter::HandleReqMoveStop(const Game::SReqMoveStop &request)
	{
		// 입장 대기 중에는 움직일 수 없다. 잘못된 요청이다.
		if (GetMap() == nullptr)
		{
			return false;
		}

		const auto client = GameCoreLib::Geometry::ToCoord2D({request.m_clientXCm, request.m_clientYCm});
		if (canReach(client))
		{
			// 1. 이동 중이면 목적지만 클라이언트가 선 자리로 바꾼다. 남은 거쳐 갈 점을 지나 거기까지 걸어가서 선다.
			if (GetDestination())
			{
				StartMoveVia(client, client);
				notifyMoveStart(client, client);
			}
		}
		else
		{
			// 2. 거기까지 갈 수 없으면 현재 서버 좌표에 서고, 그 좌표를 응답보다 먼저 보낸다.
			StopWalk();
			if (!sendMoveSync())
			{
				return false;
			}
		}

		// 3. 요청자에게 응답을 보낸다.
		return GetMap()->SendToPlayer(m_playerId, Game::MakePacketResMoveStop(GameData::EResultCode::Success));
	}

	void CCharacter::OnEnterMap() noexcept
	{
		// 이전 맵에서 걸린 이동 잠금과 이전 맵의 목적지를 지운다.
		// - 인수한 뒤 입장을 마칠 때까지는 맵이 갱신하지 않으므로(IsWorldMovePending) 이전 목적지로 걷지 않는다.
		UnlockMove();
		StopMove();

		// 죽은 채로 들어오는 것은 마을에서 부활할 때뿐이다. 주변에 알리기 전이므로 스폰 통지와 본인의 상태가 가득 찬 체력을 담는다.
		if (IsDead())
		{
			Revive();
		}
	}

	void CCharacter::OnLeaveMap() noexcept
	{
		// 캐스팅 중인 스킬이 있다면 취소한다. 놓은 스킬 객체(지속 범위)는 시전자가 없으면 피해를 계산할 수 없으므로 뺀다.
		GetSkillManager().CancelCast();
		GetSkillManager().RemoveSkillObjects();

		// 접수가 거절되면, 캐릭터가 이 맵에 남는다.
		// - 이때 지운 스킬은 되돌리지 않는다.
		// - 발생 가능한 경로 : 대상 맵이 닫히는 경우
		// - 취소한 시전에 대한 별도 통지는 보내지 않는다.
	}

	bool CCharacter::canReach(GameCoreLib::Geometry::SCoord2D client) const
	{
		const auto &movement = getMovement();
		const auto position = GetPosition();

		// 1. 걸어갈 거리가 허용치를 넘는지 본다. 아직 지나지 않은 점을 거쳐서 잰다.
		const auto toleranceCm = static_cast<double>(GameData::Server::GameCheck::CGameCheckKeyTable::GetMoveToleranceCm());
		const auto distanceCm = movement.GetDistanceToVia(position, client);
		if (distanceCm > toleranceCm)
		{
			return false;
		}

		// 2. 새로 잇는 구간을 걸어갈 수 있는지 본다. 그 앞은 이미 확인한 길이다.
		const auto segmentStart = movement.GetLastSegmentStart(position);
		return GetMap()->GetNavMesh().CanWalkStraight(segmentStart, client);
	}

	bool CCharacter::sendMoveSync() const
	{
		// 반올림하면 벽 옆에서 땅 밖으로 나갈 수 있다. 다음 요청을 판정할 때 쓰는 점과 같은 점을 보낸다.
		const auto position = GetMap()->GetNavMesh().ProjectPoint(GetPosition());
		return GetMap()->SendToPlayer(m_playerId, Game::MakePacketNotiMoveSync(static_cast<uint64>(GetNetEntityId()),
			GameCoreLib::Geometry::RoundToCm(position.m_xCm), GameCoreLib::Geometry::RoundToCm(position.m_yCm)));
	}

	Game::SObjectDataUPtr CCharacter::MakeSpawnData() const
	{
		auto upData = std::make_unique<Game::SCharacterObjectData>();
		fillSpawnData(*upData);
		upData->m_nickname = m_upRecord->m_nickname;
		upData->m_hp = GetHp();
		upData->m_maxHp = GetMaxHp();
		return upData;
	}

	double CCharacter::getMoveSpeedCmPerSecond() const noexcept
	{
		return static_cast<double>(m_upRecord->m_moveSpeedCmPerSecond);
	}
}