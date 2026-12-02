#pragma once

namespace GameServer
{
	class CMap;
	class CPlayerContents;
	class CWorldHubContents;

	class CGameServer final : public ServerNetworkLib::CServer, private Game::IServerPacketHandler, private Game::CServerPacketSender
	{
	public:
		using ServerNetworkLib::CServer::SendPacket;

		CGameServer(std::size_t workerCount, std::chrono::milliseconds frameInterval);

		// 게임 서버 시작 시 등록되는 콘텐츠를 초기화하고 런타임을 시작한다.
		[[nodiscard]]
		bool StartContents();
		void StopContents();	// 런타임에 등록된 모든 콘텐츠의 실행을 멈춘다.
		void RunNetwork(const ServerNetworkLib::SServerNetworkSettings &settings) noexcept;

		[[nodiscard]]
		bool WaitUntilReady() const noexcept;

		// 소유 콘텐츠의 워커에서 자기 플레이어에 대해서만 호출한다.
		void DrainPlayerPackets(PlayerId playerId);

	private:
		// 소유 워커의 프레임이나 완료에서만 조회한 참조를 사용한다.
		[[nodiscard]]
		std::optional<std::reference_wrapper<CPlayerContents>> findPlayerContentsOnOwnerWorker(
			ContentsRuntimeLib::ContentsInstanceId instanceId);

		bool OnConnectionRequest(const WCHAR *pIp, USHORT port) noexcept override;
		void OnAccept(UINT64 sessionId) noexcept override;
		void OnClientLeave(UINT64 sessionId) noexcept override;
		void OnError(int errorCode, WCHAR *pMessage) noexcept override;
		void OnServerReady(USHORT port) noexcept override;

		void admitSession(UINT64 sessionId);
		// 정리 콜백의 게시 여부가 아니라 세션 매핑 제거 여부를 반환한다.
		[[nodiscard]]
		bool releaseSession(UINT64 sessionId);

		// Handle 코드를 작성합니다.
		bool HandleReqLogin(UINT64 sessionId, const Game::SReqLogin &packet) noexcept override;
		bool HandleReqWorldMove(UINT64 sessionId, const Game::SReqWorldMove &packet) noexcept override;

	private:
		enum class EStartupState
		{
			Starting,
			Ready,
			Failed
		};

		ContentsRuntimeLib::CContentsRuntime 	m_runtime;
		CMapManager 							m_mapManager;

		// 콘텐츠의 소유권은 런타임에 있다. 다른 워커의 명단에는 직접 접근하지 않는다.
		std::optional<std::reference_wrapper<CWorldHubContents>> m_hub;

		// 세션 ID와 PlayerId를 매핑하는 레지스트리
		CPlayerSessionRegistry 		m_playerSessions;
		std::atomic<EStartupState> 	m_startupState{EStartupState::Starting};
	};
}