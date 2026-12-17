#pragma once

namespace DummyClient::Interface
{
	// 봇 본체가 행동·검증기에 넘기는 이벤트 종류. 이벤트마다 아래 구조체가 하나씩 있다.
	// 받는 쪽: Ready·Update·SelfArrived는 행동, Leave는 둘 다, 나머지는 검증기
	enum class EDummyEvent : std::uint8_t
	{
		Ready,					// Ready가 되었을 때 (최초 입장, 재접속 후 재입장)
		Update,					// Ready인 동안 Pump마다
		SelfArrived,			// 본체의 고정 스텝에서 자기 이동이 목적지에 도착했을 때
		Leave,					// Ready에서 벗어날 때 (단절, 재접속, 종료). 강제 종료 여부는 client.IsAbruptClose()
		Step,					// 본체가 위치를 고정 스텝 하나만큼 진행한 뒤
		MoveRequested,			// 행동이 RequestSelfMove·RequestSelfStop으로 이동 요청을 보낸 직후
		MoveStartResponse,		// 공용 훅: 이동 시작 응답
		MoveStopResponse,		// 공용 훅: 이동 정지 응답
		SelfMoveSync,			// 공용 훅: 내 캐릭터 보정
		ObservedSpawn,			// 공용 훅: 시야 입장 (월드 입장 처리 중, Ready 전에도 온다)
		ObservedDespawn,		// 공용 훅: 시야 퇴장
		ObservedClear,			// 공용 훅: 보이는 목록 비움 (단절·재입장)
		ObservedMove,			// 공용 훅: 보이는 객체의 이동 시작·정지 적용
		ObservedInconsistency,	// 공용 훅: 보이는 목록과 모순되는 시야 통지
		SkillRequested,			// 공용 훅: 공용 RequestSkill이 스킬 요청을 보낸 직후
		SkillResponse,			// 공용 훅: 스킬 응답
		ObservedSkillHit		// 공용 훅: 보이는 대상의 스킬 타격 (시전자 무관)
	};

	// 모든 이벤트 구조체의 기반. 종류는 구조체를 만들 때 정해지므로 종류와 내용이 어긋나지 않는다.
	struct SDummyEvent
	{
		const EDummyEvent m_type;

		// 종류를 확인한 뒤 실제 이벤트 구조체로 바꾼다.
		template <typename TEvent>
		[[nodiscard]]
		const TEvent &As() const noexcept
		{
			assert(m_type == TEvent::kType);
			return static_cast<const TEvent &>(*this);
		}
	};

	// 이벤트 구조체는 이 기반을 상속하고 값만 둔다. 만들 때는 기반 자리를 비워 둔다(예: SObservedDespawnEvent{{}, id}).
	template <EDummyEvent kEventType>
	struct SDummyEventOf : SDummyEvent
	{
		static constexpr EDummyEvent kType = kEventType;

		SDummyEventOf() noexcept
			: SDummyEvent{kEventType}
		{
		}
	};

	struct SReadyEvent final : SDummyEventOf<EDummyEvent::Ready>
	{
		TClock::time_point m_now;
	};

	struct SUpdateEvent final : SDummyEventOf<EDummyEvent::Update>
	{
		TClock::time_point m_now;
	};

	struct SSelfArrivedEvent final : SDummyEventOf<EDummyEvent::SelfArrived>
	{
		TClock::time_point m_now;
	};

	struct SLeaveEvent final : SDummyEventOf<EDummyEvent::Leave>
	{
	};

	struct SStepEvent final : SDummyEventOf<EDummyEvent::Step>
	{
	};

	struct SMoveRequestedEvent final : SDummyEventOf<EDummyEvent::MoveRequested>
	{
		TClock::time_point m_sentTime;
	};

	struct SMoveStartResponseEvent final : SDummyEventOf<EDummyEvent::MoveStartResponse>
	{
		GameData::EResultCode m_result;
	};

	struct SMoveStopResponseEvent final : SDummyEventOf<EDummyEvent::MoveStopResponse>
	{
		GameData::EResultCode m_result;
	};

	struct SSelfMoveSyncEvent final : SDummyEventOf<EDummyEvent::SelfMoveSync>
	{
		GameCoreLib::Geometry::SCoord2D m_before;
		GameCoreLib::Geometry::SCoord2D m_synced;
		bool m_isApplied;
	};

	struct SObservedSpawnEvent final : SDummyEventOf<EDummyEvent::ObservedSpawn>
	{
		std::uint64_t m_id;
		const GameClientLib::SObservedObject &m_object;
	};

	struct SObservedDespawnEvent final : SDummyEventOf<EDummyEvent::ObservedDespawn>
	{
		std::uint64_t m_id;
	};

	struct SObservedClearEvent final : SDummyEventOf<EDummyEvent::ObservedClear>
	{
	};

	// m_simulated는 적용 직전까지 시뮬레이션한 좌표, m_notified는 통지 좌표(출발·정지 좌표)다.
	struct SObservedMoveEvent final : SDummyEventOf<EDummyEvent::ObservedMove>
	{
		std::uint64_t m_id;
		GameCoreLib::Geometry::SCoord2D m_simulated;
		GameCoreLib::Geometry::SCoord2D m_notified;
		bool m_isStop;
	};

	struct SObservedInconsistencyEvent final : SDummyEventOf<EDummyEvent::ObservedInconsistency>
	{
		GameClientLib::EObservedInconsistency m_kind;
		std::uint64_t m_id;
	};

	struct SSkillRequestedEvent final : SDummyEventOf<EDummyEvent::SkillRequested>
	{
		std::uint32_t m_requestId;
		std::uint32_t m_skillId;
		TClock::time_point m_sentTime;
	};

	struct SSkillResponseEvent final : SDummyEventOf<EDummyEvent::SkillResponse>
	{
		GameData::EResultCode m_result;
		std::uint32_t m_requestId;
		std::uint32_t m_skillId;
	};

	struct SObservedSkillHitEvent final : SDummyEventOf<EDummyEvent::ObservedSkillHit>
	{
		std::uint64_t m_casterId;
		std::uint32_t m_skillId;
		std::uint64_t m_targetId;
		std::uint32_t m_damage;
		std::uint32_t m_hp;
	};
}
