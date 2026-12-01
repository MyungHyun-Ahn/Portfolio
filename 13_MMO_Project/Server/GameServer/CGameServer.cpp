#include "pch.h"
#include <tuple>
#include <unordered_set>
#include <vector>
#include "MHLib/serialization/ISerializable.h"
#include "IncludePacketAll.g.h"
#include "IncludeDbAll.h"
#include "IContents.h"
#include "ContentsHandle.h"
#include "CContentsRuntime.h"
#include "IServerPacketHandler.g.h"
#include "ServerPacketDispatch.g.h"
#include "ServerPacketSend.g.h"
#include "PlayerId.h"
#include "CPlayerSessionRegistry.h"
#include "Server/GameDataAll.g.h"
#include "SCoord2D.h"
#include "CObject.h"
#include "CCharacter.h"
#include "CPlayerContents.h"
#include "CWorldHubContents.h"
#include "CMap.h"
#include "CGameServer.h"

namespace GameServer
{
	using MHLib::utils::ELogLevel;
	using MHLib::utils::g_pLogger;

	CGameServer::CGameServer(std::size_t workerCount, std::chrono::milliseconds frameInterval)
		: Game::CServerPacketSender(static_cast<ServerNetworkLib::CServer &>(*this))
		, m_runtime(workerCount, frameInterval)
	{
	}

	bool CGameServer::StartContents()
	{
		// TODO : 이후 마을을 포함한 모든 맵을 동적 생성 삭제 되도록 수정한다.
		const auto townMapId = GameData::Server::Global::CGlobalKeyTable::FindDefaultTownMapId();
		if (!townMapId)
		{
			return false;
		}
		auto upHub = std::make_unique<CWorldHubContents>(*this);
		const auto hub = std::ref(*upHub);
		if (!registerPlayerContents(std::move(upHub)))
		{
			return false;
		}
		m_hub = hub;

		constexpr auto kTownInstanceId = CWorldHubContents::kInstanceId + 1;
		auto upTown = std::make_unique<CMap>(kTownInstanceId, *townMapId, *this);
		const auto town = std::ref(*upTown);
		if (!registerPlayerContents(std::move(upTown)))
		{
			return false;
		}
		m_mapsById.emplace(*townMapId, town);
		m_defaultTownMapId = *townMapId;
		return m_runtime.Start();
	}

	bool CGameServer::registerPlayerContents(std::unique_ptr<CPlayerContents> upContents)
	{
		const auto contents = std::ref(*upContents);
		const auto instanceId = contents.get().GetInstanceId();
		if (!m_runtime.RegisterContents(std::move(upContents), true))
		{
			return false;
		}
		m_playerContents.emplace(instanceId, contents);
		return true;
	}

	void CGameServer::StopContents()
	{
		for (const auto &map : m_mapsById)
		{
			// WorldMove 큐에 더 이상 이동 요청이 못들어오게 막는다.
			// - 큐에 남은 것은 버리고
			// - 워커가 이미 꺼낸 건 그대로 처리한다.
			map.second.get().CloseWorldMoveQueue();
		}

		// 큐에 남은 인계는 버리고, 워커가 이미 가져간 인계는 끝날 때까지 기다린다.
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

	bool CGameServer::OnConnectionRequest(const WCHAR *pIp, USHORT) noexcept
	{
		return std::wcscmp(pIp, L"127.0.0.1") == 0;
	}

	void CGameServer::OnAccept(UINT64 sessionId) noexcept
	{
		// 접속에 성공하면 세션을 허브 콘텐츠에 등록한다.
		if (!m_runtime.PostCompletion(m_hub->get().GetContentsHandle(), [this, sessionId]()
			{
				admitSession(sessionId);
			}))
		{
			Disconnect(sessionId);
		}
	}

	void CGameServer::OnClientLeave(UINT64 sessionId) noexcept
	{
		// 이 세션이 속한 콘텐츠에 OnPlayerDisconnected를 호출한다.
		if (releaseSession(sessionId))
		{
			return;
		}

		// 접속 등록이 아직 대기 중이면 같은 허브 큐에서 등록 뒤에 다시 확인한다.
		// - AmmitSession이 실행되지 않은 상태에 대비
		(void)m_runtime.PostCompletion(m_hub->get().GetContentsHandle(), [this, sessionId]()
			{
				(void)releaseSession(sessionId);
			});
	}

	void CGameServer::admitSession(UINT64 sessionId)
	{
		// 접속 등록과 허브 명단 등록은 같은 허브 워커에서 실행한다.
		if (m_playerSessions.GetPlayerId(sessionId))
		{
			return;
		}
		const auto playerId = m_playerSessions.RegisterSession(sessionId, CWorldHubContents::kInstanceId);
		if (playerId == PlayerId::Invalid)
		{
			Disconnect(sessionId);
			return;
		}
		m_hub->get().RegisterPlayer(playerId);
	}
	bool CGameServer::releaseSession(UINT64 sessionId)
	{
		// 1. PlayerSessionRegistry에서 세션 ID를 제거하고 PlayerId와 소유자 ID를 얻는다.
		PlayerId playerId;
		ContentsRuntimeLib::ContentsInstanceId ownerInstanceId;
		if (!m_playerSessions.RemoveSession(sessionId, playerId, ownerInstanceId))
		{
			return false;
		}

		// 2. 소유 콘텐츠의 워커에서 OnPlayerDisconnected를 호출한다.
		const auto owner = m_playerContents.find(ownerInstanceId);
		if (owner != m_playerContents.end())
		{
			(void)m_runtime.PostCompletion(owner->second.get().GetContentsHandle(), [contents = owner->second, playerId]()
				{
					contents.get().OnPlayerDisconnected(playerId);
				});
		}
		return true;
	}

	void CGameServer::DrainPlayerPackets(PlayerId playerId)
	{
		const auto sessionId = m_playerSessions.GetSessionId(playerId);
		if (!sessionId)
		{
			return;
		}

		constexpr int kMaxPacketsPerSession = 64;
		const auto recvSession = AcquireRecvSession(*sessionId);
		for (int count = 0; count < kMaxPacketsPerSession; ++count)
		{
			auto upPacket = recvSession.PopRecvPacket();
			if (!upPacket)
			{
				break;
			}
			std::uint16_t opcode = 0;
			if (!Game::DispatchServerPacket(*sessionId, *upPacket, *this, &opcode))
			{
				// 단절 콜백을 기다리는 동안 다음 프레임에서 남은 패킷을 읽지 않는다.
				(void)releaseSession(*sessionId);
				Disconnect(*sessionId);
				return;
			}
			if (opcode == static_cast<std::uint16_t>(Game::EPacketType::ReqWorldMove))
			{
				// 이동 처리 뒤에는 출발 워커가 다음 패킷을 꺼내지 않는다.
				return;
			}
		}
	}

	bool CGameServer::HandleReqLogin(UINT64 sessionId, const Game::SReqLogin &packet) noexcept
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
		if (m_playerSessions.GetOwner(*playerId) != CWorldHubContents::kInstanceId)
		{
			return SendResLogin(*replySessionId, GameData::EResultCode::Rejected, {});
		}

		auto &hub = m_hub->get();
		if (hub.HasCharacter(*playerId))
		{
			(void)SendResLogin(*replySessionId, GameData::EResultCode::DuplicateLogin, {});
			return false;
		}

		const auto &id = packet.m_loginId;
		if (id.empty() || id.size() > 20 || id.find_first_not_of(L"0123456789") != std::wstring::npos)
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
		upRecord->m_characterId = static_cast<std::uint64_t>(*playerId);
		upRecord->m_maxHp = pBaseStats->GetMaxHp();
		upRecord->m_currentHp = upRecord->m_maxHp;
		upRecord->m_attack = pBaseStats->GetAttack();
		upRecord->m_defense = pBaseStats->GetDefense();
		upRecord->m_moveSpeedCmPerSecond = pBaseStats->GetMoveSpeedCmPerSecond();
		auto upCharacter = std::make_unique<CCharacter>(std::move(upRecord));
		auto characterData = upCharacter->GetCharacterData();

		if (!upCharacter->GetRecord().m_lastLogoutMap.has_value())
		{
			// 저장한 맵이 없는 경우에만 응답에 최초 입장할 마을을 넣는다.
			characterData.m_lastLogoutMap = m_defaultTownMapId;
		}

		if (!SendResLogin(*replySessionId, GameData::EResultCode::Success, characterData))
		{
			return false;
		}
		return hub.AttachCharacter(*playerId, std::move(upCharacter));
	}

	bool CGameServer::HandleReqWorldMove(UINT64 sessionId, const Game::SReqWorldMove &packet) noexcept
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

		const auto source = m_playerContents.find(*sourceId);
		if (source == m_playerContents.end())
		{
			return false;
		}

		// 월드 이동 요청 처리. 실패 시 공통 실패 응답을 전송한다.
		do
		{
			// TODO: instanceId를 통해 이동 대상 콘텐츠를 찾는 로직으로 교체한다.
			// 1. mapId로 이동 대상 인스턴스를 찾는다. - 이후 instance 중 가장 유저가 많은 곳에 플레이어를 이동시킨다.
			// 2. instance가 없는 경우 - 새 인스턴스를 만들고 그 인스턴스에 플레이어를 이동시킨다.
			const auto target = m_mapsById.find(packet.m_mapId);
			if (target == m_mapsById.end())
			{
				break;
			}

			auto &map = target->second.get();
			const auto targetId = map.GetInstanceId();
			if (targetId == *sourceId)
			{
				break;
			}

			if (packet.m_instanceId != 0 && packet.m_instanceId != targetId)
			{
				break;
			}

			if (source->second.get().MovePlayerTo(*playerId, map
				, [this, playerId = *playerId, sourceId = *sourceId](
					std::uint32_t mapId, ContentsRuntimeLib::ContentsInstanceId instanceId) noexcept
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
			static_cast<unsigned long long>(*playerId), static_cast<unsigned long long>(*sourceId));
		return isQueued;
	}

	void CGameServer::OnError(int errorCode, WCHAR *) noexcept
	{
		g_pLogger->WriteLog(ELogLevel::Error, L"GameServer", 0, std::source_location::current(),
			L"event=network_error error_code=%d | 게임 서버 네트워크 오류가 발생했습니다.", errorCode);
	}

	void CGameServer::OnServerReady(USHORT port) noexcept
	{
		g_pLogger->WriteLog(ELogLevel::Info, L"GameServer", 0, std::source_location::current(),
			L"event=game_server_ready port=%u | 루프백 게임 로그인 서버가 준비됐습니다.", static_cast<unsigned>(port));
		m_startupState.store(EStartupState::Ready);
		m_startupState.notify_one();
	}
}