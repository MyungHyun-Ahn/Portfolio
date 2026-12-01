#include "pch.h"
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
#include "CWorldHubContents.h"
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
		auto upHub = std::make_unique<CWorldHubContents>(*this);
		const auto hub = std::ref(*upHub);
		if (!m_runtime.RegisterContents(std::move(upHub), true))
		{
			return false;
		}
		m_hub = hub;
		m_hubHandle = m_runtime.GetContentsHandle(CWorldHubContents::kInstanceId);
		return m_runtime.Start();
	}

	void CGameServer::StopContents()
	{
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
		if (!m_runtime.PostCompletion(m_hubHandle, [this, sessionId]()
			{
				admitSession(sessionId);
			}))
		{
			Disconnect(sessionId);
		}
	}

	void CGameServer::OnClientLeave(UINT64 sessionId) noexcept
	{
		(void)m_runtime.PostCompletion(m_hubHandle, [this, sessionId]()
			{
				releaseSession(sessionId);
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
	void CGameServer::releaseSession(UINT64 sessionId)
	{
		PlayerId playerId;
		ContentsRuntimeLib::ContentsInstanceId ownerInstanceId;
		if (!m_playerSessions.RemoveSession(sessionId, playerId, ownerInstanceId))
		{
			return;
		}

		// 매핑 제거와 함께 정리 대상이 확정되므로 게시할 때는 매핑 락을 잡지 않는다.
		if (ownerInstanceId == CWorldHubContents::kInstanceId)
		{
			(void)m_runtime.PostCompletion(m_hubHandle, [hub = *m_hub, playerId]()
				{
					hub.get().OnPlayerDisconnected(playerId);
				});
		}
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
			if (!Game::DispatchServerPacket(*sessionId, *upPacket, *this))
			{
				// 단절 콜백을 기다리는 동안 다음 프레임에서 남은 패킷을 읽지 않는다.
				releaseSession(*sessionId);
				Disconnect(*sessionId);
				break;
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

		// 현재는 허브 명단에서만 수신하며, 이미 캐릭터가 붙은 연결은 중복 로그인으로 거절한다.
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
		if (!SendResLogin(*replySessionId, GameData::EResultCode::Success, upCharacter->GetCharacterData()))
		{
			return false;
		}
		return hub.AttachCharacter(*playerId, std::move(upCharacter));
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