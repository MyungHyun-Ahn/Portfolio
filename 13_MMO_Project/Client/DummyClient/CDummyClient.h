#pragma once

namespace Game
{
	class IDummyBehavior;
	struct SDummyClientConfig;
	struct SDummyRunStats;

	// 봇 하나. 공용 GameClient의 로그인·월드 입장 처리를 그대로 쓰고, 세션 수명(단계 전이, 기한, 단절)만 맡는다.
	// 모든 호출은 이 봇을 담당하는 앱 워커 한 곳에서 한다.
	class CDummyClient final : public GameClient
	{
	public:
		CDummyClient(ClientNetworkLib::CClientManager &network, const SDummyClientConfig &config, SDummyRunStats &stats,
			DWORD botNumber);
		~CDummyClient() override;

		void AddBehavior(std::unique_ptr<IDummyBehavior> upBehavior);

		[[nodiscard]]
		bool Start() noexcept;
		void Close() noexcept;

		// 쌓인 네트워크 이벤트를 처리한 뒤 단계 전이와 기한을 확인하고, Ready면 행동을 돌린다.
		void Pump() noexcept;

		[[nodiscard]]
		bool IsReady() const noexcept;
		// 접속을 시작했고 아직 Ready나 종료에 이르지 않은 상태
		[[nodiscard]]
		bool IsEntering() const noexcept;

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

		void updatePhase(TClock::time_point now) noexcept;
		void enterReady(TClock::time_point now) noexcept;
		void leaveReady() noexcept;
		void setPhase(EDummyPhase phase, DWORD timeoutMilliseconds = 0) noexcept;
		void fail(const char *pReason, DWORD error = 0) noexcept;

	private:
		const SDummyClientConfig 						&m_config;
		SDummyRunStats 									&m_stats;
		const DWORD 									m_botNumber;
		const std::wstring 								m_loginId;
		EDummyPhase 									m_phase = EDummyPhase::Idle;
		TClock::time_point 								m_deadline{};
		const char 										*m_pTimeoutReason = nullptr;
		std::vector<std::unique_ptr<IDummyBehavior>> 	m_behaviors;
	};
}
