#include "pch.h"
#include "Object/CObject.h"
#include "Skill/CSkillManager.h"
#include "Object/Character/CCharacter.h"
#include "Map/CListPacketManager.h"
#include "Map/Sector/CSector.h"
#include "Map/Sector/CSectorGrid.h"
#include "Contents/CPlayerContents.h"
#include "Map/CMap.h"

namespace GameServer::Object::Character
{
	CCharacter::CCharacter(PlayerId playerId, Database::GameDB::Player::SDbCharacterUPtr upRecord) noexcept
		: CObject(GameData::EObjectType::Character, {})
		, m_playerId(playerId)
		, m_upRecord(std::move(upRecord))
		, m_skillManager(*this)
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

	bool CCharacter::CanBeDetected() const noexcept
	{
		return true;
	}

	Skill::CSkillManager &CCharacter::GetSkillManager() noexcept
	{
		return m_skillManager;
	}

	bool CCharacter::HandleReqMoveStart(const Game::SReqMoveStart &request)
	{
		// 입장 대기 중에는 움직일 수 없다. 클라이언트는 입장 완료 전에 입력을 잠그므로 잘못된 요청이다.
		if (GetMap() == nullptr)
		{
			return false;
		}
		auto &map = *GetMap();

		// 이동 잠금 중이면 거절한다. 클라이언트는 스킬 요청을 보낸 때부터, 서버는 승인한 때부터 잠금을 잰다. 그 차이만큼은 봐준다.
		const std::chrono::milliseconds lockTolerance{GameData::Server::GameCheck::CGameCheckKeyTable::GetSkillMoveLockToleranceMs()};
		const auto now = std::chrono::steady_clock::now();
		if (now + lockTolerance < m_moveLockedUntil)
		{
			// 드물게만 생기므로 부하 시험에서도 보이도록 Info로 남긴다. 남은 잠금 - 허용 오차가 스킬과 이동 요청의 도착 간격 차이다.
			MHLib::utils::g_pLogger->WriteLog(MHLib::utils::ELogLevel::Info, L"GameServer", 0, std::source_location::current(),
				L"event=move_start_rejected reason=move_locked player_id=%llu instance_id=%llu remaining_lock_ms=%lld tolerance_ms=%lld"
				L" | 이동 잠금 중인 이동 시작 요청을 거절했습니다.",
				static_cast<uint64>(m_playerId), static_cast<uint64>(map.GetInstanceId()),
				static_cast<int64>(std::chrono::duration_cast<std::chrono::milliseconds>(m_moveLockedUntil - now).count()),
				static_cast<int64>(lockTolerance.count()));

			// 클라이언트는 요청을 보내면서 이미 걷기 시작했다. 서버가 서 있는 자리를 응답보다 먼저 알려 그 자리로 돌아오게 한다.
			if (!sendMoveSync())
			{
				return false;
			}

			return map.SendToPlayer(m_playerId, Game::MakePacketResMoveStart(GameData::EResultCode::Rejected));
		}

		// 1. 목적지를 맵 경계로 잘라 현재 서버 좌표에서 출발한다. 클라이언트도 같은 경계로 잘라 같은 목적지로 간다.
		StartMove(map.ClampToBounds({static_cast<double>(request.m_destXCm), static_cast<double>(request.m_destYCm)}));

		// 2. 필요하면 보정을 응답보다 먼저 보낸다.
		if (!sendMoveSyncIfNeeded(request.m_clientXCm, request.m_clientYCm))
		{
			return false;
		}

		// 3. 요청자에게 응답을 보낸다.
		if (!map.SendToPlayer(m_playerId, Game::MakePacketResMoveStart(GameData::EResultCode::Success)))
		{
			return false;
		}

		// 4. 주변 플레이어에게 시작점과 목적지를 알린다. 요청자는 이미 움직이고 있으므로 뺀다.
		notifyMoveStart(m_playerId);
		return true;
	}

	bool CCharacter::HandleReqMoveStop(const Game::SReqMoveStop &request)
	{
		// 입장 대기 중에는 움직일 수 없다. 잘못된 요청이다.
		if (GetMap() == nullptr)
		{
			return false;
		}

		// 1. 이동 중이었을 때만 현재 서버 좌표에서 멈추고 주변 플레이어에게 알린다. 요청자는 이미 멈췄으므로 뺀다.
		if (GetDestination())
		{
			StopMove();
			notifyMoveStop(m_playerId);
		}

		// 2. 필요하면 보정을 응답보다 먼저 보낸다.
		if (!sendMoveSyncIfNeeded(request.m_clientXCm, request.m_clientYCm))
		{
			return false;
		}

		// 3. 요청자에게 응답을 보낸다.
		return GetMap()->SendToPlayer(m_playerId, Game::MakePacketResMoveStop(GameData::EResultCode::Success));
	}

	void CCharacter::LockMove(TimePoint until)
	{
		// 잠금이 겹치면 늦게 끝나는 쪽을 남긴다. 긴 잠금 뒤에 짧은 잠금 스킬을 써도 앞의 잠금이 줄지 않는다. 클라이언트도 더 긴 잠금을 유지한다.
		m_moveLockedUntil = (std::max)(m_moveLockedUntil, until);
		if (GetDestination())
		{
			StopMove();
			notifyMoveStop(m_playerId);
		}
	}

	void CCharacter::OnEnterMap() noexcept
	{
		// 이전 맵에서 걸린 이동 잠금과 이전 맵의 목적지를 지운다.
		// - 인수한 뒤 입장을 마칠 때까지는 맵이 갱신하지 않으므로(IsWorldMovePending) 이전 목적지로 걷지 않는다.
		m_moveLockedUntil = {};
		StopMove();
	}

	void CCharacter::OnLeaveMap() noexcept
	{
		// 캐스팅 중인 스킬이 있다면 취소한다. 놓은 스킬 객체(지속 범위)는 시전자가 없으면 피해를 계산할 수 없으므로 뺀다.
		m_skillManager.CancelCast();
		m_skillManager.RemoveSkillObjects();

		// 접수가 거절되면, 캐릭터가 이 맵에 남는다.
		// - 이때 지운 스킬은 되돌리지 않는다.
		// - 발생 가능한 경로 : 대상 맵이 닫히는 경우
		// - 취소한 시전에 대한 별도 통지는 보내지 않는다.
	}

	bool CCharacter::sendMoveSyncIfNeeded(int32 clientXCm, int32 clientYCm) const
	{
		// 거리가 허용치보다 클 때만 보정한다.
		const auto toleranceCm = static_cast<double>(GameData::Server::GameCheck::CGameCheckKeyTable::GetMoveToleranceCm());
		const auto position = GetPosition();
		const auto distanceCm = std::hypot(position.m_xCm - clientXCm, position.m_yCm - clientYCm);
		if (distanceCm <= toleranceCm)
		{
			return true;
		}

		return sendMoveSync();
	}

	bool CCharacter::sendMoveSync() const
	{
		const auto position = GetPosition();
		return GetMap()->SendToPlayer(m_playerId, Game::MakePacketNotiMoveSync(static_cast<uint64>(GetNetEntityId()),
			GameCoreLib::Geometry::RoundToCm(position.m_xCm), GameCoreLib::Geometry::RoundToCm(position.m_yCm)));
	}

	Game::SObjectDataUPtr CCharacter::MakeSpawnData() const
	{
		auto upData = std::make_unique<Game::SCharacterObjectData>();
		fillSpawnData(*upData);
		upData->m_nickname = m_upRecord->m_nickname;
		return upData;
	}

	double CCharacter::getMoveSpeedCmPerSecond() const noexcept
	{
		return static_cast<double>(m_upRecord->m_moveSpeedCmPerSecond);
	}
}