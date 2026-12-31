#pragma once

namespace DummyClient
{
	// 봇 하나(본체). 공용 GameClient의 로그인·월드 입장 처리를 그대로 쓰고, 세션 수명(단계 전이, 기한, 단절)과
	// 위치 진행(자기·주변 이동 고정 스텝)을 맡는다. 무엇을 할지는 행동이, 응답·통지 판정은 검증기가 맡는다.
	// 모든 호출은 이 봇을 담당하는 앱 워커 한 곳에서 한다.
	class CDummyClient final : public Game::GameClient
	{
	public:
		CDummyClient(ClientNetworkLib::CClientManager &network, const Config::SDummyClientConfig &config, SDummyRunStats &stats,
			DWORD botNumber);
		~CDummyClient() override;

		void AddBehavior(std::unique_ptr<Interface::IDummyBehavior> upBehavior);
		void AddValidator(std::unique_ptr<Interface::IDummyValidator> upValidator);

		[[nodiscard]]
		bool Start() noexcept;
		void Close() noexcept;

		// 쌓인 네트워크 이벤트를 처리한 뒤 단계 전이와 기한을 확인하고, Ready면 위치를 진행한 뒤 행동을 돌린다.
		void Pump() noexcept;

		// 실행 기한이 지나면 부른다. 행동은 새 요청을 멈추고, Runner는 미응답 요청이 0이 될 때까지 기다린 뒤 닫는다.
		void BeginDrain() noexcept;
		// 행동이 새 요청을 보내도 되는가. 죽어 있거나, 실행 정리 중이거나, 정상 종료로 끊기를 기다리는 중이면 false다.
		[[nodiscard]]
		bool CanStartAction() const noexcept;

		// 재접속을 위해 끊을 수 있는가. 죽어서 부활을 기다리는 봇도 끊는다.
		[[nodiscard]]
		bool CanDisconnectForReconnect() const noexcept;
		// 재접속을 위해 끊는다. 정상 종료는 미응답이 0이 된 뒤 Pump에서 닫고, 강제 종료는 바로 닫는다.
		void DisconnectForReconnect(bool isAbrupt) noexcept;
		// 재접속을 위해 끊었고 종료 이벤트까지 처리해 다시 접속할 수 있다.
		[[nodiscard]]
		bool CanReconnectNow() const noexcept;
		// 지금 닫는 연결이 강제 종료인가. 검증기가 남은 요청을 미응답과 버린 요청으로 나눌 때 쓴다.
		[[nodiscard]]
		bool IsAbruptClose() const noexcept;
		// 입장 중이거나, Ready인데 응답을 기다리는 이동 요청이 있다.
		[[nodiscard]]
		bool HasPendingWork() const noexcept;

		[[nodiscard]]
		bool IsReady() const noexcept;
		// 접속을 시작했고 아직 Ready나 종료에 이르지 않은 상태
		[[nodiscard]]
		bool IsEntering() const noexcept;

		// 행동이 이동을 보내는 통로. 장애물이 있으면 돌아가며, 꺾이는 점마다 본체가 다음 구간을 보낸다.
		[[nodiscard]]
		bool RequestSelfMove(double targetXCm, double targetYCm) noexcept;
		// 이동 중 정지를 보낸다. 보냈으면 검증기에 MoveRequested 이벤트를 알린다.
		[[nodiscard]]
		bool RequestSelfStop() noexcept;

		// 실패를 기록하고 연결을 닫는다. 이미 닫는 중이면 무시한다. 행동·검증기도 이 함수로 실패를 알린다.
		void Fail(const char *pReason, DWORD error = 0, UINT64 detail = 0) noexcept;

		[[nodiscard]]
		const std::wstring &GetLoginId() const noexcept;

		// 접두사 + 5자리 번호 (예: BOT_00001)
		[[nodiscard]]
		static std::wstring MakeLoginId(const std::wstring &botPrefix, DWORD botNumber);

	private:
		using GameClient::Connect;
		using GameClient::Disconnect;
		using GameClient::Tick;

		bool onConnect() noexcept override;
		void onRecvRejected() noexcept override;
		void onGameDisconnected(bool wasConnected, DWORD error) noexcept override;
		void onSelfSkillCast(std::uint32_t requestId, std::uint32_t skillId, GameCoreLib::Geometry::SCoord2D origin,
			GameCoreLib::Geometry::SCoord2D aim) noexcept override;
		void onSkillResponse(GameData::EResultCode result, std::uint32_t requestId, std::uint32_t skill) noexcept override;
		void onObservedSkillHit(std::uint64_t casterId, std::uint32_t skillId, std::uint64_t targetId, std::uint32_t damage,
			std::uint32_t hp) noexcept override;
		void onMoveStartRequested() noexcept override;
		void onMoveStartResponse(GameData::EResultCode result) noexcept override;
		void onMoveStopResponse(GameData::EResultCode result) noexcept override;
		void onSelfDeath() noexcept override;
		void onReviveResponse(GameData::EResultCode result) noexcept override;
		void onSelfMoveSync(GameCoreLib::Geometry::SCoord2D before, GameCoreLib::Geometry::SCoord2D synced,
			bool isApplied) noexcept override;
		void onObservedSpawn(std::uint64_t id, const GameClientLib::SObservedObject &object) noexcept override;
		void onObservedDespawn(std::uint64_t id) noexcept override;
		void onObservedClear() noexcept override;
		void onObservedCorrection(std::uint64_t id, GameCoreLib::Geometry::SCoord2D simulated, GameCoreLib::Geometry::SCoord2D notified,
			bool isStop) noexcept override;
		void onObservedInconsistency(GameClientLib::EObservedInconsistency kind, std::uint64_t id) noexcept override;

		void updatePhase(TClock::time_point now) noexcept;
		[[nodiscard]]
		bool configureSelfMovement() noexcept;
		void notifyValidators(const Interface::SDummyEvent &event) noexcept;
		void notifyBehaviors(const Interface::SDummyEvent &event) noexcept;
		void stepMovement(TClock::time_point now) noexcept;
		void enterReady(TClock::time_point now) noexcept;
		void leaveReady() noexcept;
		void setPhase(EDummyPhase phase, DWORD timeoutMilliseconds = 0) noexcept;

	private:
		const Config::SDummyClientConfig							&m_config;
		SDummyRunStats 												&m_stats;
		const DWORD 												m_botNumber;
		const std::wstring 											m_loginId;
		EDummyPhase 												m_phase = EDummyPhase::Idle;
		TClock::time_point 											m_deadline{};
		const char 													*m_pTimeoutReason = nullptr;
		bool 														m_isDraining = false;
		bool 														m_hasBeenReady = false;
		bool 														m_isGracefulDisconnecting = false;			// 정상 종료로 끊기를 기다리는 중
		bool 														m_isAbruptClose = false;
		bool 														m_isReconnectRequested = false;
		bool 														m_isReconnecting = false;		// 재접속을 시작했고 아직 Ready가 아니다
		bool 														m_isFieldTransferPending = false;	// FIELD_MAP_ID로의 맵 이동 응답을 기다리는 중
		TClock::time_point 											m_gracefulDisconnectDeadline{};
		const TClock::duration 										m_moveTick;
		TClock::time_point 											m_lastStepTime{};
		TClock::time_point 											m_lastSkillStepTime{};
		// 응답을 기다리는 스킬 요청 (정상 종료 대기용. 짝짓기는 CSkillValidator)
		size_t 														m_pendingSkillCount = 0;
		TClock::duration 											m_unsteppedTime{};
		std::vector<std::unique_ptr<Interface::IDummyBehavior>>		m_behaviors;
		std::vector<std::unique_ptr<Interface::IDummyValidator>>	m_validators;
	};
}
