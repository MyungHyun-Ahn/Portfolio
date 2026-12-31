#pragma once

namespace GameServer
{
	class CGameServer final : public ServerNetworkLib::CServer, private Game::IServerPacketHandler, private Game::CServerPacketSender
	{
	public:
		using ServerNetworkLib::CServer::SendPacket;

		// config는 서버보다 오래 살아야 한다(Main이 소유한다).
		explicit CGameServer(const Config::SGameServerConfig &config);

		// 게임 서버 시작 시 등록되는 콘텐츠를 초기화하고 런타임을 시작한다.
		[[nodiscard]]
		bool StartContents();
		void StopContents();	// 런타임에 등록된 모든 콘텐츠의 실행을 멈춘다.
		void RunNetwork(const ServerNetworkLib::SServerNetworkSettings &settings) noexcept;

		[[nodiscard]]
		bool WaitUntilReady() const noexcept;

		// 소유 콘텐츠의 워커에서 자기 플레이어에 대해서만 호출한다.
		void DrainPlayerPackets(PlayerId playerId);
		// 소유 콘텐츠의 워커에서 자기 플레이어에 대해서만 호출한다. 연결을 끊기 시작했으면 true를 반환한다.
		// 플레이어 상태는 뒤따르는 단절 콜백(OnPlayerDisconnected)이 정리한다.
		[[nodiscard]]
		bool DisconnectPlayer(PlayerId playerId);

		// 콘텐츠가 PlayerId로 패킷을 보낸다. 패킷은 Game::MakePacket()으로 만든다. 세션 ID는 이 안에서만 찾는다.
		// 연결이 없거나 송신 큐가 받지 않으면 false를 반환한다.
		[[nodiscard]]
		bool SendPacketToPlayer(PlayerId playerId, const ServerNetworkLib::SendPacketPtr &spPacket);
		// 목록의 플레이어들에게 같은 패킷을 보낸다. 세션 등록부 락은 한 번만 잡고, 모든 수신자가 같은 버퍼를 공유한다.
		// 연결이 없는 플레이어는 건너뛴다. 수신자별 실패는 알리지 않으며, 끊긴 수신자는 자기 단절 경로로 정리된다.
		void SendPacketToPlayers(const PlayerIdVec &playerIds, const ServerNetworkLib::SendPacketPtr &spPacket);

		// 지표 수집용. 로그 스레드에서 맵 인원을 읽는다.
		[[nodiscard]]
		const Map::CMapManager &GetMapManager() const noexcept
		{
			return m_mapManager;
		}

	private:
		// 소유 워커의 프레임이나 완료에서만 조회한 포인터를 사용한다. 없는 인스턴스면 nullptr이다.
		[[nodiscard]]
		Contents::CPlayerContents *findPlayerContentsOnOwnerWorker(ContentsRuntimeLib::ContentsInstanceId instanceId);

		bool OnConnectionRequest(const WCHAR *pIp, uint16 port) noexcept override;
		void OnAccept(uint64 sessionId) noexcept override;
		void OnClientLeave(uint64 sessionId) noexcept override;
		void OnError(int32 errorCode, WCHAR *pMessage) noexcept override;
		void OnServerReady(uint16 port) noexcept override;

		void admitSession(uint64 sessionId);
		// 정리 콜백의 게시 여부가 아니라 세션 매핑 제거 여부를 반환한다.
		[[nodiscard]]
		bool releaseSession(uint64 sessionId);
		// mapId 맵의 인스턴스를 찾아 플레이어를 넘긴다. 맵 이동과 마을 부활이 함께 쓴다. instanceId가 0이면 서버가 인스턴스를 고른다.
		// 옮겨도 되는 플레이어인지는 부르는 쪽이 source의 워커에서 먼저 확인한다. false면 플레이어는 source에 그대로 있다.
		// true면 대상 맵이 캐릭터를 넘겨받은 뒤 그 맵의 워커에서 sendSuccess를 부른다.
		[[nodiscard]]
		bool movePlayerToMap(PlayerId playerId, Contents::CPlayerContents &source, uint32 mapId,
			ContentsRuntimeLib::ContentsInstanceId instanceId, WorldMoveResponse &&sendSuccess);

		// 생성된 디스패처(Game::DispatchServerPacket)가 부르는 패킷 핸들러다. 플레이어를 가진 콘텐츠의 워커에서 실행된다.
		bool HandleReqLogin(uint64 sessionId, const Game::SReqLogin &packet) noexcept override;
		bool HandleReqWorldMove(uint64 sessionId, const Game::SReqWorldMove &packet) noexcept override;
		bool HandleReqWorldMoveCompletion(uint64 sessionId, const Game::SReqWorldMoveCompletion &packet) noexcept override;
		bool HandleReqRevive(uint64 sessionId, const Game::SReqRevive &packet) noexcept override;
		bool HandleReqMoveStart(uint64 sessionId, const Game::SReqMoveStart &packet) noexcept override;
		bool HandleReqMoveStop(uint64 sessionId, const Game::SReqMoveStop &packet) noexcept override;
		bool HandleReqSkill(uint64 sessionId, const Game::SReqSkill &packet) noexcept override;

	private:
		enum class EStartupState
		{
			Starting,
			Ready,
			Failed
		};

		ContentsRuntimeLib::CContentsRuntime 	m_runtime;
		Map::CMapManager						m_mapManager;

		// 콘텐츠의 소유권은 런타임에 있다. 다른 워커의 명단에는 직접 접근하지 않는다.
		Contents::CWorldHubContents				*m_pHub{};

		// 세션 ID와 PlayerId를 매핑하는 레지스트리
		Session::CPlayerSessionRegistry	m_playerSessions;
		std::atomic<EStartupState>		m_startupState{EStartupState::Starting};
		const Config::SGameServerConfig	&m_config;
	};
}