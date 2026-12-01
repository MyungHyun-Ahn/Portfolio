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

		[[nodiscard]] 	// 게임 서버 시작 시 등록되는 콘텐츠를 초기화하고 런타임을 시작한다.
		bool StartContents();
		void StopContents();	// 런타임에 등록된 모든 콘텐츠의 실행을 멈춘다.
		void RunNetwork(const ServerNetworkLib::SServerNetworkSettings &settings) noexcept;

		[[nodiscard]]
		bool WaitUntilReady() const noexcept;

		// 소유 콘텐츠의 워커에서 자기 플레이어에 대해서만 호출한다.
		void DrainPlayerPackets(PlayerId playerId);

	private:
		[[nodiscard]]	// Contents의 실행권을 ContentsRuntime에 넘기고, InstanceId로 Contents를 찾을 수 있게 등록한다.
		bool registerPlayerContents(std::unique_ptr<CPlayerContents> upContents);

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
		enum class EStartupState { Starting, Ready, Failed };

		ContentsRuntimeLib::CContentsRuntime m_runtime;
		// 콘텐츠의 소유권은 런타임에 있다. 다른 워커의 명단에는 직접 접근하지 않는다.
		std::optional<std::reference_wrapper<CWorldHubContents>> m_hub;
		// 워커 시작 전에 등록하며 실행 중에는 변경하지 않는다.
		std::unordered_map<ContentsRuntimeLib::ContentsInstanceId, std::reference_wrapper<CPlayerContents>> m_playerContents;
		std::unordered_map<std::uint32_t, std::reference_wrapper<CMap>> m_mapsById;
		std::uint32_t m_defaultTownMapId = 0;

		// 세션 ID와 PlayerId를 매핑하는 레지스트리s
		CPlayerSessionRegistry m_playerSessions;
		std::atomic<EStartupState> m_startupState{EStartupState::Starting};
	};
}