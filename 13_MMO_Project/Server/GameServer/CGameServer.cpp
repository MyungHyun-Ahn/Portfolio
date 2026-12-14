#include "pch.h"
#include "Config/SWorldSettings.h"
#include "Config/SProfileSettings.h"
#include "Config/SGameServerConfig.h"
#include "Session/CPlayerSessionRegistry.h"
#include "Object/CObject.h"
#include "Skill/CSkillManager.h"
#include "Object/Character/CCharacter.h"
#include "Map/Sector/CSector.h"
#include "Map/Sector/CSectorGrid.h"
#include "Contents/CPlayerContents.h"
#include "Contents/CWorldHubContents.h"
#include "Map/CMap.h"
#include "Map/CMapManager.h"
#include "CGameServer.h"

namespace GameServer
{
	using MHLib::utils::ELogLevel;
	using MHLib::utils::g_pLogger;

	CGameServer::CGameServer(const Config::SGameServerConfig &config)
		: Game::CServerPacketSender(static_cast<ServerNetworkLib::CServer &>(*this))
		, m_runtime(config.m_contents.m_workerCount, config.m_contents.m_frameInterval, config.m_contents.m_delegatePolicy)
		, m_mapManager(m_runtime, *this, Contents::CWorldHubContents::kInstanceId + 1, config.m_world.m_sectorViewRadius)
		, m_config(config)
	{
	}

	bool CGameServer::StartContents()
	{
		auto upHub = std::make_unique<Contents::CWorldHubContents>(*this, m_mapManager);
		// 소유권을 런타임에 넘기기 전에 포인터를 잡아 둔다.
		Contents::CWorldHubContents *const pHub = upHub.get();
		if (!m_runtime.RegisterContents(std::move(upHub), true))
		{
			return false;
		}
		m_pHub = pHub;
		return m_runtime.Start();
	}

	Contents::CPlayerContents *CGameServer::findPlayerContentsOnOwnerWorker(
		ContentsRuntimeLib::ContentsInstanceId instanceId)
	{
		if (instanceId == Contents::CWorldHubContents::kInstanceId)
		{
			return m_pHub;
		}
		return m_mapManager.FindMapOnOwnerWorker(instanceId);
	}

	void CGameServer::StopContents()
	{
		// 큐에 남은 인계는 버리고, 워커가 이미 가져간 인계는 끝날 때까지 기다린다.
		m_mapManager.CloseWorldMoveQueues();
		m_runtime.Stop();
		m_playerSessions.Clear();
	}

	void CGameServer::RunNetwork(const ServerNetworkLib::SServerNetworkSettings &settings) noexcept
	{
		g_pLogger->RegisterLogProducer();
		if (Start(settings) == FALSE)
		{
			m_startupState.store(EStartupState::Failed);
			m_startupState.notify_one();
		}
	}

	bool CGameServer::WaitUntilReady() const noexcept
	{
		m_startupState.wait(EStartupState::Starting);
		return m_startupState.load() == EStartupState::Ready;
	}

	bool CGameServer::OnConnectionRequest(const WCHAR *, uint16) noexcept
	{
		// 접근 범위는 리슨 주소(IP)로 정한다. 루프백이면 로컬만, Tailscale 주소면 tailnet 안의 원격 클라이언트도 받는다.
		return true;
	}

	void CGameServer::OnAccept(uint64 sessionId) noexcept
	{
		// 접속에 성공하면 세션을 허브 콘텐츠에 등록한다.
		if (!m_runtime.PostCompletion(m_pHub->GetContentsHandle(), [this, sessionId]()
			{
				admitSession(sessionId);
			}))
		{
			Disconnect(sessionId);
		}
	}

	void CGameServer::OnClientLeave(uint64 sessionId) noexcept
	{
		// 이 세션이 속한 콘텐츠에 OnPlayerDisconnected를 호출한다.
		if (releaseSession(sessionId))
		{
			return;
		}

		// 접속 등록이 아직 대기 중이면 같은 허브 큐에서 등록 뒤에 다시 확인한다.
		// - admitSession이 실행되지 않은 상태에 대비
		(void)m_runtime.PostCompletion(m_pHub->GetContentsHandle(), [this, sessionId]()
			{
				(void)releaseSession(sessionId);
			});
	}

	void CGameServer::admitSession(uint64 sessionId)
	{
		// 접속 등록과 허브 명단 등록은 같은 허브 워커에서 실행한다.
		if (m_playerSessions.GetPlayerId(sessionId))
		{
			return;
		}
		const auto playerId = m_playerSessions.RegisterSession(sessionId, Contents::CWorldHubContents::kInstanceId);
		if (playerId == PlayerId::Invalid)
		{
			Disconnect(sessionId);
			return;
		}
		m_pHub->RegisterPlayer(playerId);
		g_pLogger->WriteLog(ELogLevel::Info, L"GameServer", 0, std::source_location::current(),
			L"event=player_admitted player_id=%llu session_id=%llu | 접속을 플레이어로 등록했습니다.",
			static_cast<uint64>(playerId), sessionId);
	}
	bool CGameServer::releaseSession(uint64 sessionId)
	{
		// 1. PlayerSessionRegistry에서 세션 ID를 제거하고 PlayerId와 소유자 ID를 얻는다.
		PlayerId playerId;
		ContentsRuntimeLib::ContentsInstanceId ownerInstanceId;
		if (!m_playerSessions.RemoveSession(sessionId, playerId, ownerInstanceId))
		{
			return false;
		}

		// 2. 소유 콘텐츠의 워커에서 OnPlayerDisconnected를 호출한다.
		(void)m_runtime.PostCompletion(m_runtime.GetContentsHandle(ownerInstanceId), [this, ownerInstanceId, playerId]()
			{
				if (Contents::CPlayerContents *const pOwner = findPlayerContentsOnOwnerWorker(ownerInstanceId))
				{
					pOwner->OnPlayerDisconnected(playerId);
				}
			});
		return true;
	}

	void CGameServer::DrainPlayerPackets(PlayerId playerId)
	{
		const auto sessionId = m_playerSessions.GetSessionId(playerId);
		if (!sessionId)
		{
			return;
		}

		constexpr int32 kMaxPacketsPerSession = 64;
		const auto recvSession = AcquireRecvSession(*sessionId);
		for (int32 count = 0; count < kMaxPacketsPerSession; ++count)
		{
			auto upPacket = recvSession.PopRecvPacket();
			if (!upPacket)
			{
				return;
			}
			uint16 opcode = 0;
			std::chrono::steady_clock::duration elapsed{};
			if (!Game::DispatchServerPacket(*sessionId, *upPacket, *this, &opcode, &elapsed))
			{
				// 단절 콜백을 기다리는 동안 다음 프레임에서 남은 패킷을 읽지 않는다.
				(void)releaseSession(*sessionId);
				Disconnect(*sessionId);
				return;
			}
			const auto slowHandlerThreshold = m_config.m_profile.m_slowHandlerThreshold;
			if (slowHandlerThreshold.count() != 0 && elapsed > slowHandlerThreshold)
			{
				const char *pPacketName = Game::ToString(static_cast<Game::EPacketType>(opcode));
				g_pLogger->WriteLog(ELogLevel::Error, L"GameServer", 0, std::source_location::current(),
					L"event=slow_packet_handler player_id=%llu session_id=%llu packet=%hs elapsed_us=%lld limit_ms=%lld"
					L" | 패킷 처리가 기준 시간을 넘었습니다.",
					static_cast<uint64>(playerId), *sessionId, pPacketName,
					static_cast<int64>(std::chrono::duration_cast<std::chrono::microseconds>(elapsed).count()),
					static_cast<int64>(slowHandlerThreshold.count()));
			}
			if (opcode == static_cast<uint16>(Game::EPacketType::ReqWorldMove))
			{
				// 이동 처리 뒤에는 출발 워커가 다음 패킷을 꺼내지 않는다.
				return;
			}
		}
		// 남은 패킷은 다음 프레임에서 꺼낸다.
		g_pLogger->WriteLog(ELogLevel::Error, L"GameServer", 0, std::source_location::current(),
			L"event=player_packet_drain_limited player_id=%llu limit=%d | 한 프레임의 세션당 패킷 처리 상한에 걸렸습니다.",
			static_cast<uint64>(playerId), kMaxPacketsPerSession);
	}

	bool CGameServer::DisconnectPlayer(PlayerId playerId)
	{
		const auto sessionId = m_playerSessions.GetSessionId(playerId);
		if (!sessionId)
		{
			return false;
		}

		(void)releaseSession(*sessionId);
		Disconnect(*sessionId);
		return true;
	}

	bool CGameServer::SendPacketToPlayer(PlayerId playerId, const ServerNetworkLib::SendPacketPtr &spPacket)
	{
		const auto sessionId = m_playerSessions.GetSessionId(playerId);
		if (!sessionId)
		{
			return false;
		}

		return Game::CServerPacketSender::SendPacket(*sessionId, spPacket);
	}

	void CGameServer::SendPacketToPlayers(const PlayerIdVec &playerIds, const ServerNetworkLib::SendPacketPtr &spPacket)
	{
		if (playerIds.empty())
		{
			return;
		}

		// 락을 잡은 채로 보내지 않도록 세션 ID를 먼저 모은다.
		SessionIdVec sessionIds;
		m_playerSessions.GetSessionIds(playerIds, sessionIds);
		// 같은 버퍼를 여러 세션에 보낼 때는 세션 목록 송신을 쓴다(송신 수를 셀 opcode를 보내기 전에 읽는다).
		(void)Game::CServerPacketSender::SendPacket(sessionIds, spPacket);
	}

	bool CGameServer::HandleReqLogin(uint64 sessionId, const Game::SReqLogin &packet) noexcept
	{
		const auto playerId = m_playerSessions.GetPlayerId(sessionId);
		if (!playerId)
		{
			return false;
		}
		const auto replySessionId = m_playerSessions.GetSessionId(*playerId);
		if (!replySessionId)
		{
			return false;
		}

		// 입장 대기 중에는 허브 상태에 접근하지 않는다.
		if (m_playerSessions.GetOwner(*playerId) != Contents::CWorldHubContents::kInstanceId)
		{
			return SendResLogin(*replySessionId, GameData::EResultCode::Rejected, {});
		}

		auto &hub = *m_pHub;
		if (hub.HasCharacter(*playerId))
		{
			(void)SendResLogin(*replySessionId, GameData::EResultCode::DuplicateLogin, {});
			return false;
		}

		// 로그인 ID는 ASCII 영문 대소문자·숫자·'_'만 1~20자 허용한다. 클라이언트의 IsValidLoginId와 같은 규칙이다.
		constexpr std::wstring_view kLoginIdCharacters = L"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_";
		constexpr std::size_t kMaxLoginIdUnits = 20;
		const auto &id = packet.m_loginId;
		if (id.empty() || id.size() > kMaxLoginIdUnits || id.find_first_not_of(kLoginIdCharacters) != std::wstring::npos)
		{
			(void)SendResLogin(*replySessionId, GameData::EResultCode::InvalidLoginId, {});
			return false;
		}

		// 임시 기본 스텟 등록
		// - TODO : DB 연결 후에는 저장 행을 읽어와서 캐릭터를 만든다.
		const auto *pBaseStats = GameData::Server::Player::CCharacterBaseStatsTable::FindDefault();
		if (pBaseStats == nullptr)
		{
			(void)SendResLogin(*replySessionId, GameData::EResultCode::Rejected, {});
			return false;
		}

		// 루프백에서만 임시 저장 행을 새로 만든다. DB에서 조회한 행은 초기 스탯으로 덮어쓰지 않는다.
		auto upRecord = std::make_unique<Database::GameDB::Player::SDbCharacter>();
		upRecord->m_characterId = static_cast<uint64>(*playerId);
		upRecord->m_maxHp = pBaseStats->GetMaxHp();
		upRecord->m_currentHp = upRecord->m_maxHp;
		upRecord->m_attack = pBaseStats->GetAttack();
		upRecord->m_defense = pBaseStats->GetDefense();
		upRecord->m_moveSpeedCmPerSecond = pBaseStats->GetMoveSpeedCmPerSecond();
		// 캐릭터 생성 기능이 생기기 전까지 로그인 ID를 닉네임으로 쓴다. 시각은 DB가 채우는 값이라 루프백에서만 직접 넣는다.
		upRecord->m_nickname = id;
		const auto now = std::chrono::floor<std::chrono::milliseconds>(std::chrono::system_clock::now());
		upRecord->m_createDt = now;
		upRecord->m_updateDt = now;
		auto spCharacter = std::make_shared<Object::Character::CCharacter>(*playerId, std::move(upRecord));
		auto characterData = spCharacter->GetCharacterData();

		if (!spCharacter->GetRecord().m_lastLogoutMap.has_value())
		{
			// 저장한 맵이 없는 경우에만 응답에 최초 입장할 마을을 넣는다.
			characterData.m_lastLogoutMap = GameData::Server::Global::CGlobalKeyTable::GetDefaultTownMapId();
		}

		if (!SendResLogin(*replySessionId, GameData::EResultCode::Success, characterData))
		{
			return false;
		}
		return hub.AttachCharacter(*playerId, std::move(spCharacter));
	}

	bool CGameServer::HandleReqWorldMove(uint64 sessionId, const Game::SReqWorldMove &packet) noexcept
	{
		const auto playerId = m_playerSessions.GetPlayerId(sessionId);
		if (!playerId)
		{
			return false;
		}

		const auto sourceId = m_playerSessions.GetOwner(*playerId);
		if (!sourceId)
		{
			return false;
		}

		Contents::CPlayerContents *const pSource = findPlayerContentsOnOwnerWorker(*sourceId);
		if (pSource == nullptr)
		{
			return false;
		}

		// 월드 이동 요청 처리. 실패 시 공통 실패 응답을 전송한다.
		do
		{
			if (!pSource->CanMovePlayer(*playerId))
			{
				break;
			}

			Map::CMap *const pTarget = m_mapManager.FindOrCreateMap(packet.m_mapId, packet.m_instanceId, *sourceId);
			if (pTarget == nullptr)
			{
				break;
			}

			if (pSource->MovePlayerTo(*playerId, *pTarget
				, [this, playerId = *playerId, sourceId = *sourceId](
					uint32 mapId, ContentsRuntimeLib::ContentsInstanceId instanceId) noexcept
				{
					// 이 콜백은 이동 타켓 콘텐츠의 워커에서 이동 성공 후 호출된다.
					const auto replySessionId = m_playerSessions.GetSessionId(playerId);
					if (!replySessionId || !m_playerSessions.ChangeOwner(playerId, sourceId, instanceId))
					{
						return false;
					}

					if (SendResWorldMove(*replySessionId, GameData::EResultCode::Success, mapId, instanceId))
					{
						return true;
					}

					(void)releaseSession(*replySessionId);
					Disconnect(*replySessionId);
					return false;
				}))
			{
				return true;
			}
		} while (0);

		const bool isQueued = SendResWorldMove(sessionId, GameData::EResultCode::Rejected, 0, 0);
		g_pLogger->WriteLog(ELogLevel::Debug, L"GameServer", 0, std::source_location::current(),
			L"event=world_move_rejected player_id=%llu source_instance_id=%llu | 출발 콘텐츠에서 월드 이동을 거절했습니다.",
			static_cast<uint64>(*playerId), static_cast<uint64>(*sourceId));
		return isQueued;
	}

	bool CGameServer::HandleReqWorldMoveCompletion(uint64 sessionId, const Game::SReqWorldMoveCompletion &) noexcept
	{
		const auto playerId = m_playerSessions.GetPlayerId(sessionId);
		if (!playerId)
		{
			return false;
		}

		const auto ownerId = m_playerSessions.GetOwner(*playerId);
		if (!ownerId)
		{
			return false;
		}

		// 허브 소속이면 확정할 입장이 없다.
		Map::CMap *const pOwnerMap = m_mapManager.FindMapOnOwnerWorker(*ownerId);
		if (pOwnerMap == nullptr)
		{
			return SendResWorldMoveCompletion(sessionId, GameData::EResultCode::Rejected, 0, 0, 0);
		}

		// 입장 대기 중인 플레이어만 스폰한다. 이미 입장한 플레이어의 요청은 거절한다.
		auto &map = *pOwnerMap;
		const auto spCharacter = map.SpawnPendingPlayer(*playerId);
		if (!spCharacter)
		{
			return SendResWorldMoveCompletion(sessionId, GameData::EResultCode::Rejected, 0, 0, 0);
		}

		const auto netEntityId = static_cast<uint64>(spCharacter->GetNetEntityId());
		const auto position = spCharacter->GetPosition();
		const auto spawnXCm = static_cast<int32>(position.m_xCm);
		const auto spawnYCm = static_cast<int32>(position.m_yCm);

		// 1. 주변에 있는 다른 객체의 정보를 나에게 보낸다.
		if (!map.SendObjectsInViewTo(*playerId))
		{
			return false;
		}

		// 2. 나에게 완료 응답을 보낸다.
		if (!SendResWorldMoveCompletion(sessionId, GameData::EResultCode::Success, netEntityId, spawnXCm, spawnYCm))
		{
			return false;
		}

		// 3. 응답이 송신 큐에 접수된 뒤에만 섹터에 등록하고 일반 요청을 허용한다. 내가 입장했음을 주변의 다른 유저에게 보낸다.
		if (!map.ActivatePlayer(*playerId))
		{
			return false;
		}

		g_pLogger->WriteLog(ELogLevel::Debug, L"GameServer", 0, std::source_location::current(),
			L"event=world_entered player_id=%llu instance_id=%llu net_entity_id=%llu spawn_x_cm=%d spawn_y_cm=%d | 맵 입장을 확정했습니다.",
			static_cast<uint64>(*playerId), static_cast<uint64>(*ownerId), netEntityId, spawnXCm, spawnYCm);
		return true;
	}

	bool CGameServer::HandleReqMoveStart(uint64 sessionId, const Game::SReqMoveStart &packet) noexcept
	{
		const auto playerId = m_playerSessions.GetPlayerId(sessionId);
		if (!playerId)
		{
			return false;
		}

		const auto ownerId = m_playerSessions.GetOwner(*playerId);
		if (!ownerId)
		{
			return false;
		}

		// 허브 소속이면 아직 맵에 들어가지 않았다.
		Map::CMap *const pOwnerMap = m_mapManager.FindMapOnOwnerWorker(*ownerId);
		if (pOwnerMap == nullptr)
		{
			g_pLogger->WriteLog(ELogLevel::Info, L"GameServer", 0, std::source_location::current(),
				L"event=move_start_rejected reason=not_in_map player_id=%llu owner_id=%llu | 맵에 들어가기 전의 이동 시작 요청을 거절했습니다.",
				static_cast<uint64>(*playerId), static_cast<uint64>(*ownerId));
			return SendResMoveStart(sessionId, GameData::EResultCode::Rejected);
		}

		Object::Character::CCharacter *const pCharacter = pOwnerMap->FindCharacter(*playerId);
		if (pCharacter == nullptr)
		{
			return false;
		}

		// 검사와 처리는 캐릭터가 한다. 응답과 통지는 송신 순서를 지키도록 캐릭터가 맵의 송신 함수로 보낸다.
		return pCharacter->HandleReqMoveStart(packet);
	}

	bool CGameServer::HandleReqMoveStop(uint64 sessionId, const Game::SReqMoveStop &packet) noexcept
	{
		const auto playerId = m_playerSessions.GetPlayerId(sessionId);
		if (!playerId)
		{
			return false;
		}

		const auto ownerId = m_playerSessions.GetOwner(*playerId);
		if (!ownerId)
		{
			return false;
		}

		// 허브 소속이면 아직 맵에 들어가지 않았다.
		Map::CMap *const pOwnerMap = m_mapManager.FindMapOnOwnerWorker(*ownerId);
		if (pOwnerMap == nullptr)
		{
			return SendResMoveStop(sessionId, GameData::EResultCode::Rejected);
		}

		Object::Character::CCharacter *const pCharacter = pOwnerMap->FindCharacter(*playerId);
		if (pCharacter == nullptr)
		{
			return false;
		}

		// 검사와 처리는 캐릭터가 한다. 응답과 통지는 송신 순서를 지키도록 캐릭터가 맵의 송신 함수로 보낸다.
		return pCharacter->HandleReqMoveStop(packet);
	}

	bool CGameServer::HandleReqSkill(uint64 sessionId, const Game::SReqSkill &packet) noexcept
	{
		const auto playerId = m_playerSessions.GetPlayerId(sessionId);
		if (!playerId)
		{
			return false;
		}

		const auto ownerId = m_playerSessions.GetOwner(*playerId);
		if (!ownerId)
		{
			return false;
		}

		// 허브 소속이면 아직 맵에 들어가지 않았다.
		Map::CMap *const pOwnerMap = m_mapManager.FindMapOnOwnerWorker(*ownerId);
		if (pOwnerMap == nullptr)
		{
			return SendResSkill(sessionId, GameData::EResultCode::Rejected, packet.m_requestId, packet.m_skillId, 0, 0);
		}

		Object::Character::CCharacter *const pCharacter = pOwnerMap->FindCharacter(*playerId);
		if (pCharacter == nullptr)
		{
			return false;
		}

		// 검사와 처리는 캐릭터의 스킬 매니저가 한다. 응답과 통지는 매니저가 맵의 송신 함수로 보낸다.
		return pCharacter->GetSkillManager().UseSkill(packet);
	}

	void CGameServer::OnError(int32 errorCode, WCHAR *) noexcept
	{
		g_pLogger->WriteLog(ELogLevel::Error, L"GameServer", 0, std::source_location::current(),
			L"event=network_error error_code=%d | 게임 서버 네트워크 오류가 발생했습니다.", errorCode);
	}

	void CGameServer::OnServerReady(uint16 port) noexcept
	{
		g_pLogger->WriteLog(ELogLevel::Info, L"GameServer", 0, std::source_location::current(),
			L"event=game_server_ready port=%u | 루프백 게임 로그인 서버가 준비됐습니다.", static_cast<uint32>(port));
		m_startupState.store(EStartupState::Ready);
		m_startupState.notify_one();
	}
}