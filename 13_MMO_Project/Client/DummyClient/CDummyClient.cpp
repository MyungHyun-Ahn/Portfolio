#include "pch.h"
#include "CClientManager.h"
#include "CClient.h"
#include "GameClient.g.h"
#include "Client/GameDataAll.g.h"
#include "Interface/IDummyBehavior.h"
#include "Interface/SDummyEvent.h"
#include "Interface/IDummyValidator.h"
#include "Move/SMoveBehaviorConfig.h"
#include "Hunt/SHuntBehaviorConfig.h"
#include "Config/SReconnectConfig.h"
#include "View/SViewConfig.h"
#include "Config/SDummyClientConfig.h"
#include "Move/SMoveStats.h"
#include "View/SViewStats.h"
#include "Hunt/SHuntStats.h"
#include "Skill/SSkillStats.h"
#include "SDummyRunStats.h"
#include "CDummyClient.h"

namespace DummyClient
{
	namespace
	{
		// GameServer·UE 클라이언트와 같은 패킷 코드
		constexpr BYTE kPacketCode = 0x77;
	}

	CDummyClient::CDummyClient(ClientNetworkLib::CClientManager &network, const Config::SDummyClientConfig &config, SDummyRunStats &stats,
		DWORD botNumber)
		: GameClient(network)
		, m_config(config)
		, m_stats(stats)
		, m_botNumber(botNumber)
		, m_loginId(MakeLoginId(config.m_botPrefix, botNumber))
		, m_moveTick(TMilliseconds(config.m_moveTickMilliseconds))
	{
	}

	CDummyClient::~CDummyClient() = default;

	void CDummyClient::AddBehavior(std::unique_ptr<Interface::IDummyBehavior> upBehavior)
	{
		m_behaviors.push_back(std::move(upBehavior));
	}

	void CDummyClient::notifyValidators(const Interface::SDummyEvent &event) noexcept
	{
		for (auto &upValidator : m_validators)
		{
			upValidator->OnEvent(*this, event);
		}
	}

	void CDummyClient::notifyBehaviors(const Interface::SDummyEvent &event) noexcept
	{
		for (auto &upBehavior : m_behaviors)
		{
			upBehavior->OnEvent(*this, event);
		}
	}

	void CDummyClient::AddValidator(std::unique_ptr<Interface::IDummyValidator> upValidator)
	{
		m_validators.push_back(std::move(upValidator));
	}

	bool CDummyClient::Start() noexcept
	{
		if (!Connect(m_config.m_ip.c_str(), m_config.m_port, kPacketCode, m_config.m_connectTimeoutMilliseconds))
		{
			m_stats.RecordFailure("connect_submit_failed", m_botNumber, m_phase);
			if (m_isReconnectRequested)
			{
				++m_stats.m_reconnectFailures;
			}
			return false;
		}
		if (m_isReconnectRequested)
		{
			m_isReconnectRequested = false;
			m_isReconnecting = true;
			++m_stats.m_reconnectStarted;
		}
		setPhase(EDummyPhase::ConnectRequested);
		return true;
	}

	void CDummyClient::Close() noexcept
	{
		if (m_phase == EDummyPhase::Idle || m_phase == EDummyPhase::Closing || m_phase == EDummyPhase::Terminal)
		{
			return;
		}
		leaveReady();
		setPhase(EDummyPhase::Closing);
		Disconnect();
	}

	void CDummyClient::Pump() noexcept
	{
		const auto now = TClock::now();
		if (m_lastSkillStepTime != TClock::time_point{})
		{
			StepSkills(std::chrono::duration<double>(now - m_lastSkillStepTime).count());
		}
		m_lastSkillStepTime = now;
		// 진행 → 수신 순서다(UE와 같다). 이번에 받은 통지·보정은 받은 좌표에 둔 채 다음 Pump부터 진행한다.
		if (m_phase == EDummyPhase::Ready)
		{
			stepMovement(now);
		}
		const size_t eventCount = Tick();
		m_stats.m_maxTickEvents = (std::max)(m_stats.m_maxTickEvents, static_cast<UINT64>(eventCount));
		updatePhase(now);
		if (m_phase != EDummyPhase::Ready)
		{
			return;
		}
		if (m_isGracefulDisconnecting)
		{
			if (GetPendingMoveCount() == 0 && m_pendingSkillCount == 0 && !IsRevivePending())
			{
				Close();
				return;
			}
			if (now >= m_gracefulDisconnectDeadline)
			{
				Fail("graceful_disconnect_timeout");
				return;
			}
		}
		// 죽어 있을 때만 보내진다. 마을 부활은 부활 대기 시간이 지나야 하고, 응답을 기다리는 동안에는 다시 보내지 않는다.
		if (!m_isDraining && !m_isGracefulDisconnecting)
		{
			(void)RequestRevive(m_config.m_isRevivedInPlace);
		}
		notifyBehaviors(Interface::SUpdateEvent{{}, now});
	}

	void CDummyClient::BeginDrain() noexcept
	{
		m_isDraining = true;
	}

	bool CDummyClient::CanStartAction() const noexcept
	{
		return CanDisconnectForReconnect() && !IsSelfDead();
	}

	bool CDummyClient::CanDisconnectForReconnect() const noexcept
	{
		return IsReady() && !m_isDraining && !m_isGracefulDisconnecting;
	}

	void CDummyClient::DisconnectForReconnect(bool isAbrupt) noexcept
	{
		m_isReconnectRequested = true;
		if (isAbrupt)
		{
			++m_stats.m_abruptDisconnects;
			m_isAbruptClose = true;
			Close();
			return;
		}
		++m_stats.m_gracefulDisconnects;
		m_isGracefulDisconnecting = true;
		m_gracefulDisconnectDeadline = TClock::now() + TMilliseconds(m_config.m_drainTimeoutMilliseconds);
	}

	bool CDummyClient::CanReconnectNow() const noexcept
	{
		return m_isReconnectRequested && m_phase == EDummyPhase::Terminal && !IsActive();
	}

	bool CDummyClient::IsAbruptClose() const noexcept
	{
		return m_isAbruptClose;
	}

	bool CDummyClient::HasPendingWork() const noexcept
	{
		return IsEntering() || (IsReady() && (GetPendingMoveCount() != 0 || m_pendingSkillCount != 0 || IsRevivePending()));
	}

	bool CDummyClient::IsReady() const noexcept
	{
		return m_phase == EDummyPhase::Ready;
	}

	bool CDummyClient::IsEntering() const noexcept
	{
		return m_phase >= EDummyPhase::ConnectRequested && m_phase < EDummyPhase::Ready;
	}

	std::wstring CDummyClient::MakeLoginId(const std::wstring &botPrefix, DWORD botNumber)
	{
		wchar_t digits[Config::SDummyClientConfig::kBotNumberDigits + 1]{};
		swprintf_s(digits, L"%05lu", botNumber);
		return botPrefix + digits;
	}

	bool CDummyClient::onConnect() noexcept
	{
		setPhase(EDummyPhase::Connected);
		if (!RequestLogin(m_loginId))
		{
			Fail("login_send_failed");
			return false;
		}
		setPhase(EDummyPhase::LoginPending, m_config.m_loginTimeoutMilliseconds);
		m_pTimeoutReason = "login_timeout";
		return true;
	}

	void CDummyClient::onRecvRejected() noexcept
	{
		// 공용 핸들러가 패킷을 거절했다(역직렬화 실패, 단계에 맞지 않는 응답 등). 첫 건만 기록하고 연결을 닫는다.
		Fail("recv_rejected");
	}

	void CDummyClient::onGameDisconnected(bool wasConnected, DWORD error) noexcept
	{
		// 세션은 처음 닫힌 사유 하나만 남긴다. 우리가 Disconnect로 닫았으면 ERROR_OPERATION_ABORTED이고,
		// 닫기 전에 이미 다른 이유(서버 종료, 소켓 오류 등)로 끊겼으면 그 사유가 남는다. 이벤트를 늦게 꺼내 Closing이어도 구분된다.
		const bool isClosedByUs = m_phase == EDummyPhase::Closing && error == ERROR_OPERATION_ABORTED;
		if (!isClosedByUs)
		{
			const char *pReason = m_phase == EDummyPhase::Closing ? "disconnected_before_close"
				: wasConnected ? "unexpected_disconnect" : "connect_failed";
			m_stats.RecordFailure(pReason, m_botNumber, m_phase, error);
			m_isReconnectRequested = false;
			if (m_isReconnecting)
			{
				++m_stats.m_reconnectFailures;
			}
		}
		leaveReady();
		setPhase(EDummyPhase::Terminal);
		m_isFieldTransferPending = false;
		m_isGracefulDisconnecting = false;
		m_isAbruptClose = false;
		m_isReconnecting = false;
	}

	bool CDummyClient::RequestSelfMove(double targetXCm, double targetYCm) noexcept
	{
		return StartSelfMove(targetXCm, targetYCm, false);
	}

	bool CDummyClient::RequestSelfStop() noexcept
	{
		if (!StopSelfMove())
		{
			return false;
		}
		notifyValidators(Interface::SMoveRequestedEvent{{}, TClock::now()});
		return true;
	}

	// 공용 RequestSkill이 요청을 보낸 직후 부른다. 응답은 요청마다 하나씩 온다.
	// 대기 수는 정상 종료가 응답을 기다리는 데만 쓴다. 짝짓기와 판정은 CSkillValidator가 한다.
	void CDummyClient::onSelfSkillCast(std::uint32_t requestId, std::uint32_t skillId, GameCoreLib::Geometry::SCoord2D,
		GameCoreLib::Geometry::SCoord2D) noexcept
	{
		++m_pendingSkillCount;
		notifyValidators(Interface::SSkillRequestedEvent{{}, requestId, skillId, TClock::now()});
	}

	void CDummyClient::onSkillResponse(GameData::EResultCode result, std::uint32_t requestId, std::uint32_t skill) noexcept
	{
		if (m_pendingSkillCount != 0)
		{
			--m_pendingSkillCount;
		}
		notifyValidators(Interface::SSkillResponseEvent{{}, result, requestId, skill});
	}

	void CDummyClient::onObservedSkillHit(std::uint64_t casterId, std::uint32_t skillId, std::uint64_t targetId, std::uint32_t damage,
		std::uint32_t hp) noexcept
	{
		notifyValidators(Interface::SObservedSkillHitEvent{{}, casterId, skillId, targetId, damage, hp});
	}

	void CDummyClient::onMoveStartRequested() noexcept
	{
		notifyValidators(Interface::SMoveRequestedEvent{{}, TClock::now()});
	}

	void CDummyClient::onMoveStartResponse(GameData::EResultCode result) noexcept
	{
		notifyValidators(Interface::SMoveStartResponseEvent{{}, result});
	}

	void CDummyClient::onMoveStopResponse(GameData::EResultCode result) noexcept
	{
		notifyValidators(Interface::SMoveStopResponseEvent{{}, result});
	}

	void CDummyClient::onSelfDeath() noexcept
	{
		++m_stats.m_deaths;
	}

	void CDummyClient::onReviveResponse(GameData::EResultCode result) noexcept
	{
		// 부활 대기 시간은 공용 클라이언트가 지키므로, 거절은 서버의 오류이거나 마을로 옮기지 못한 것이다.
		if (result != GameData::EResultCode::Success)
		{
			Fail("revive_rejected", static_cast<DWORD>(result));
			return;
		}
		++m_stats.m_revives;
		// 맵을 옮기지 않고 살아났으면 행동을 처음부터 다시 시작한다. 다른 맵에서 살아났으면 입장을 마치고 Ready가 될 때 시작한다.
		if (GetWorldEntry().GetState() == GameClientLib::CWorldEntryState::EState::Completed)
		{
			notifyBehaviors(Interface::SReadyEvent{{}, TClock::now()});
		}
	}

	void CDummyClient::onSelfMoveSync(GameCoreLib::Geometry::SCoord2D before, GameCoreLib::Geometry::SCoord2D synced,
		bool isApplied) noexcept
	{
		notifyValidators(Interface::SSelfMoveSyncEvent{{}, before, synced, isApplied});
	}

	void CDummyClient::onObservedSpawn(std::uint64_t id, const GameClientLib::SObservedObject &object) noexcept
	{
		notifyValidators(Interface::SObservedSpawnEvent{{}, id, object});
	}

	void CDummyClient::onObservedDespawn(std::uint64_t id) noexcept
	{
		notifyValidators(Interface::SObservedDespawnEvent{{}, id});
	}

	void CDummyClient::onObservedClear() noexcept
	{
		notifyValidators(Interface::SObservedClearEvent{});
	}

	void CDummyClient::onObservedCorrection(std::uint64_t id, GameCoreLib::Geometry::SCoord2D simulated,
		GameCoreLib::Geometry::SCoord2D notified,
		bool isStop) noexcept
	{
		notifyValidators(Interface::SObservedMoveEvent{{}, id, simulated, notified, isStop});
	}

	void CDummyClient::onObservedInconsistency(GameClientLib::EObservedInconsistency kind, std::uint64_t id) noexcept
	{
		notifyValidators(Interface::SObservedInconsistencyEvent{{}, kind, id});
	}

	// MOVE_TICK_MS 간격으로 위치를 진행하고 시야 표본을 뜬다. 한 구간 안에서는 직선 등속 이동이라 서버 틱과 달라도 위치는 같다.
	void CDummyClient::stepMovement(TClock::time_point now) noexcept
	{
		m_unsteppedTime += now - m_lastStepTime;
		m_lastStepTime = now;
		const double tickSeconds = std::chrono::duration<double>(m_moveTick).count();
		while (m_unsteppedTime >= m_moveTick)
		{
			m_unsteppedTime -= m_moveTick;
			StepNearbyMovement(tickSeconds);
			// 정리 중에는 걷지 않는다. 걷다가 꺾이는 점에 닿으면 다음 구간을 요청해 미응답이 비지 않는다.
			const auto step = CanStartAction() ? StepSelfMovement(tickSeconds) : GameClientLib::EMovementStep::Idle;
			notifyValidators(Interface::SStepEvent{});
			// Ready에서는 맵 이동을 기다리지 않으므로 중단은 송신 실패뿐이다. 행동의 상태는 닫으면서 보내는 Leave가 정리한다.
			if (step == GameClientLib::EMovementStep::Interrupted)
			{
				Fail("move_start_send_failed");
				return;
			}
			if (step != GameClientLib::EMovementStep::Arrived)
			{
				continue;
			}
			notifyBehaviors(Interface::SSelfArrivedEvent{{}, now});
		}
	}

	// 응답 핸들러는 공용 코드의 final 함수라서, Tick 직후 공용 상태를 조회해 전이를 판단한다.
	void CDummyClient::updatePhase(TClock::time_point now) noexcept
	{
		using EWorldState = GameClientLib::CWorldEntryState::EState;
		const EWorldState worldState = GetWorldEntry().GetState();
		switch (m_phase)
		{
		case EDummyPhase::LoginPending:
			if (GetLoginState() == ELoginState::Rejected)
			{
				Fail("login_rejected");
				return;
			}
			if (GetLoginState() != ELoginState::Accepted)
			{
				break;
			}
			// 공용 HandleResLogin은 로그인 성공 시 ReqWorldMove까지 보낸다. 한 번의 Tick에서 이동 응답까지 처리됐을 수 있으므로
			// 월드 이동 상태(Waiting, Loading, Rejected)는 이어서 바로 확인한다.
			setPhase(EDummyPhase::WorldEntryPending, m_config.m_worldEntryTimeoutMilliseconds);
			m_pTimeoutReason = "world_entry_timeout";
			[[fallthrough]];
		case EDummyPhase::WorldEntryPending:
			if (worldState == EWorldState::Rejected)
			{
				Fail("world_move_rejected");
				return;
			}
			// 필드로의 이동은 응답 전까지 마을의 입장 상태(Completed)에 머문다. 대기가 풀렸는데 그대로면 거절된 것이다.
			if (m_isFieldTransferPending && worldState == EWorldState::Completed)
			{
				if (!GetWorldEntry().IsMovePending())
				{
					Fail("field_move_rejected");
					return;
				}
				break;
			}
			if (worldState == EWorldState::Loading)
			{
				// 더미는 불러올 레벨이 없으므로 이동 설정 직후 바로 완료를 보낸다. 입장 기한은 이어서 적용한다.
				if (!configureSelfMovement())
				{
					Fail("self_movement_config_failed");
					return;
				}
				if (!RequestWorldMoveCompletion())
				{
					Fail("world_completion_send_failed");
					return;
				}
				m_isFieldTransferPending = false;
				m_phase = EDummyPhase::WorldEntryCompletionPending;
				++m_stats.m_phaseEntries[static_cast<size_t>(m_phase)];
			}
			break;
		case EDummyPhase::WorldEntryCompletionPending:
			if (worldState == EWorldState::Rejected)
			{
				Fail("world_completion_rejected");
				return;
			}
			if (worldState == EWorldState::Completed)
			{
				// FIELD_MAP_ID가 있으면 마을에서는 Ready가 되지 않고 바로 필드로 옮긴다. 입장 기한을 새로 건다.
				if (m_config.m_fieldMapId != 0 && GetWorldEntry().GetMapId() != m_config.m_fieldMapId)
				{
					if (!RequestWorldMove(m_config.m_fieldMapId))
					{
						Fail("field_move_send_failed");
						return;
					}
					m_isFieldTransferPending = true;
					setPhase(EDummyPhase::WorldEntryPending, m_config.m_worldEntryTimeoutMilliseconds);
					m_pTimeoutReason = "world_entry_timeout";
					return;
				}
				enterReady(now);
				return;
			}
			break;
		case EDummyPhase::Ready:
			// 마을에서 부활하면 로딩으로 넘어간다. 처음 접속했을 때와 같이 마을 입장을 마치고, FIELD_MAP_ID가 있으면 다시 필드로 옮긴다.
			if (worldState == EWorldState::Loading)
			{
				leaveReady();
				setPhase(EDummyPhase::WorldEntryPending, m_config.m_worldEntryTimeoutMilliseconds);
				m_pTimeoutReason = "world_entry_timeout";
			}
			return;
		default:
			return;
		}
		if (m_deadline != TClock::time_point{} && now >= m_deadline)
		{
			Fail(m_pTimeoutReason);
		}
	}

	// 기본(100%)은 UE와 같은 공용 설정 경로를 쓴다. 비율을 바꾸면 같은 테이블 값에서 속도만 바꿔 서버와 일부러 어긋나게 한다.
	bool CDummyClient::configureSelfMovement() noexcept
	{
		constexpr double kPercentScale = 100.0;
		const DWORD speedPercent = m_config.m_move.m_selfSpeedPercent;
		if (speedPercent == Move::SMoveBehaviorConfig::kDefaultSelfSpeedPercent)
		{
			return ConfigureWorldMovement();
		}
		const auto *pStats = GameData::Client::Player::CCharacterBaseStatsTable::FindDefault();
		const auto *pNavMesh = GameData::Client::World::CMapTable::FindNavMesh(GetWorldEntry().GetMapId());
		if (pStats == nullptr || pNavMesh == nullptr)
		{
			return false;
		}
		return ConfigureWorldMovement(pStats->GetMoveSpeedCmPerSecond() * speedPercent / kPercentScale, *pNavMesh);
	}

	void CDummyClient::enterReady(TClock::time_point now) noexcept
	{
		setPhase(EDummyPhase::Ready);
		if (!m_hasBeenReady)
		{
			m_hasBeenReady = true;
			++m_stats.m_firstReady;
		}
		if (m_isReconnecting)
		{
			m_isReconnecting = false;
			++m_stats.m_reconnectReady;
		}
		m_lastStepTime = now;
		m_unsteppedTime = {};
		notifyBehaviors(Interface::SReadyEvent{{}, now});
	}

	void CDummyClient::leaveReady() noexcept
	{
		if (m_phase != EDummyPhase::Ready)
		{
			return;
		}
		const Interface::SLeaveEvent leaveEvent{};
		notifyValidators(leaveEvent);
		notifyBehaviors(leaveEvent);
		// 남은 스킬 요청의 미응답·버림은 CSkillValidator가 센다.
		m_pendingSkillCount = 0;
	}

	void CDummyClient::setPhase(EDummyPhase phase, DWORD timeoutMilliseconds) noexcept
	{
		m_phase = phase;
		++m_stats.m_phaseEntries[static_cast<size_t>(phase)];
		m_deadline = timeoutMilliseconds == 0 ? TClock::time_point{} : TClock::now() + TMilliseconds(timeoutMilliseconds);
	}

	const std::wstring &CDummyClient::GetLoginId() const noexcept
	{
		return m_loginId;
	}

	void CDummyClient::Fail(const char *pReason, DWORD error, UINT64 detail) noexcept
	{
		if (m_phase == EDummyPhase::Closing || m_phase == EDummyPhase::Terminal)
		{
			return;
		}
		m_stats.RecordFailure(pReason, m_botNumber, m_phase, error, detail);
		if (m_isReconnecting)
		{
			++m_stats.m_reconnectFailures;
			// 이어서 오는 종료 이벤트가 같은 재접속 실패를 다시 세지 않게 한다.
			m_isReconnecting = false;
		}
		// 실패로 닫는 연결은 다시 접속하지 않는다.
		m_isReconnectRequested = false;
		Close();
	}
}
