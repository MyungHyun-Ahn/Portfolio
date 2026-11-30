#pragma once

namespace GameServer
{
	class CWorldHubContents;

	class CGameServer final : public ServerNetworkLib::CServer, private Game::IServerPacketHandler, private Game::CServerPacketSender
	{
	public:
		using ServerNetworkLib::CServer::SendPacket;

		CGameServer(std::size_t workerCount, std::chrono::milliseconds frameInterval);

		[[nodiscard]]
		bool StartContents();
		void StopContents();
		void RunNetwork(const ServerNetworkLib::SServerNetworkSettings &settings) noexcept;

		[[nodiscard]]
		bool WaitUntilReady() const noexcept;

		// 소유 콘텐츠의 워커에서 자기 플레이어에 대해서만 호출한다.
		void DrainPlayerPackets(PlayerId playerId);

	private:
		bool OnConnectionRequest(const WCHAR *pIp, USHORT port) noexcept override;
		void OnAccept(UINT64 sessionId) noexcept override;
		void OnClientLeave(UINT64 sessionId) noexcept override;
		void OnError(int errorCode, WCHAR *pMessage) noexcept override;
		void OnServerReady(USHORT port) noexcept override;

		void admitSession(UINT64 sessionId);
		void releaseSession(UINT64 sessionId);


		// Handle 코드를 작성합니다.
		bool HandleReqLogin(UINT64 sessionId, const Game::SReqLogin &packet) noexcept override;

	private:
		enum class EStartupState { Starting, Ready, Failed };

		ContentsRuntimeLib::CContentsRuntime m_runtime;
		ContentsRuntimeLib::ContentsHandle m_hubHandle;
		// 소유권은 런타임에 있다. 네트워크 콜백은 메일박스에만 넣고 허브를 직접 호출하지 않는다.
		std::optional<std::reference_wrapper<CWorldHubContents>> m_hub;

		// 세션 ID와 PlayerId를 매핑하는 레지스트리s
		CPlayerSessionRegistry m_playerSessions;
		std::atomic<EStartupState> m_startupState{EStartupState::Starting};
	};
}