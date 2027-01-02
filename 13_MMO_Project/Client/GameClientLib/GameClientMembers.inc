public:
	void SetApproach(double marginCm, double holdIntervalSeconds) noexcept;
	void StepApproach() noexcept;
	[[nodiscard]]
	bool RequestSkillOrApproach(std::uint32_t skillId, std::uint64_t targetId) noexcept;
	void CancelApproach() noexcept;
	[[nodiscard]]
	bool GetApproachTarget(std::uint64_t& outTargetId) const noexcept;

	// 경과 시간(초)만큼 진행한다. 서버 틱과 같을 필요가 없다(CSelfMovement 참고).
	void StepNearbyMovement(double deltaSeconds) noexcept
	{
		m_observedObjects.Step(deltaSeconds, [this](std::uint64_t id, GameCoreLib::Geometry::SCoord2D position)
			{
				onObservedPosition(id, position.m_xCm, position.m_yCm, false);
			});
	}
	// navMesh는 이 맵에 있는 동안 유효해야 한다.
	bool ConfigureWorldMovement(double speedCmPerSecond, const GameCoreLib::Navigation::CNavMesh& navMesh) noexcept;
	// 로드된 클라이언트 테이블에서 이동 속도와 현재 맵의 내비메시를 찾아 위 함수로 설정한다. 입장 대기(Loading) 중에만 성공한다.
	// 테이블 묶음(CGameDataTables)은 프로세스에 하나만 둘 수 있으므로 앱이 시작할 때 한 번 로드해 끝까지 들고 있어야 한다.
	[[nodiscard]]
	bool ConfigureWorldMovement() noexcept;
	// 갈 수 없는 곳이면 가장 가까운 땅을 목적지로 한다. 장애물이 있으면 돌아가는 길을 구해 첫 구간을 보낸다.
	// 나머지 구간은 StepSelfMovement가 꺾이는 점에 닿을 때마다 보낸다.
	// isHeld는 누르고 있는 동안의 주기 전송이다. 이전 이동 요청의 응답이 모두 오기 전에는 보내지 않는다(016).
	// 클릭 한 번(isHeld가 false)은 응답을 기다리지 않고 보낸다.
	bool StartSelfMove(double x, double y, bool isHeld) noexcept;
	bool StopSelfMove() noexcept;
	[[nodiscard]] bool RequestSkill(std::uint32_t skillId, std::uint64_t targetId, int aimXCm, int aimYCm) noexcept;
	[[nodiscard]] bool FindSkillTarget(std::uint32_t skillId, double aimX, double aimY, std::uint64_t& outTargetId) const noexcept;
	[[nodiscard]] bool GetSelfCastProgress(double& outFraction) const noexcept { return m_skillState.GetSelfCastProgress(outFraction); }
	[[nodiscard]] bool GetSkillCooldown(std::uint32_t skillId, double& outRemain, double& outTotal) const noexcept;
	[[nodiscard]] bool IsMoveLocked() const noexcept { return m_skillState.IsMoveLocked(); }
	void StepSkills(double deltaSeconds) noexcept;
	// 꺾이는 점에 닿으면 다음 구간의 이동을 요청하고 계속 걷는다. 요청하지 못하면 그 점에서 멈추고 Interrupted를 돌려준다.
	GameClientLib::EMovementStep StepSelfMovement(double deltaSeconds) noexcept;
	std::size_t GetPendingMoveCount() const noexcept
	{
		return m_pendingMoves;
	}
	const std::optional<GameClientLib::CSelfMovement>& GetSelfMovement() const noexcept
	{
		return m_selfMovement;
	}
	// 내 체력과 최대 체력이다. 맵에 들어올 때마다 완료 응답보다 먼저 받으므로 입장을 마치면 채워져 있다.
	// 그 뒤에 체력은 NotiSkillHit와 NotiHpChange로 바뀐다.
	std::uint32_t GetSelfHp() const noexcept
	{
		return m_selfHp;
	}
	std::uint32_t GetSelfMaxHp() const noexcept
	{
		return m_selfMaxHp;
	}
	// 내 체력이 0이 된 뒤부터 부활을 승인받을 때까지다. 그동안 이동, 스킬, 맵 이동 요청은 보내지 않고 false를 돌려준다.
	bool IsSelfDead() const noexcept
	{
		return m_isSelfDead;
	}
	// IsSelfDead()일 때 마을 부활과 자동 부활까지 각각 남은 초를 읽는다.
	void GetReviveRemainingSeconds(std::uint32_t& outTownSeconds, std::uint32_t& outAutoSeconds) const noexcept;
	// 죽어 있을 때 부활을 요청한다. 응답을 기다리는 동안에는 다시 보내지 않는다. 보내지 않았으면 false다.
	// - useItem이 true면 부활 아이템을 써서 그 자리에서 바로 살아난다.
	// - false면 마을의 스폰 좌표에서 살아난다. 죽은 뒤 부활 대기 시간(GlobalKey 7)이 지나야 보낸다.
	//   마을이 다른 맵이면 승인된 뒤 GetWorldEntry()가 그 맵의 Loading이 되고, 그 뒤는 맵 이동을 승인받았을 때와 같다.
	// - 거절되면 부활 대기 시간과 자동 부활 시간을 처음부터 다시 잰다.
	[[nodiscard]]
	bool RequestRevive(bool useItem) noexcept;
	// 부활을 요청하고 응답을 기다리는 중인가.
	bool IsRevivePending() const noexcept
	{
		return m_isRevivePending;
	}
	// 죽은 뒤 자동 부활 시간(GlobalKey 8)이 되면 마을 부활을 요청한다. 화면이 있는 클라이언트가 매 프레임 부른다.
	void StepRevive() noexcept;
	using ELoginState = GameClientLib::CLoginState::EState;

	[[nodiscard]]
	bool RequestLogin(const std::wstring& loginId) noexcept;
	[[nodiscard]]
	bool RequestWorldMoveCompletion() noexcept;
	// 입장을 마친 맵에서 다른 맵으로 옮기기를 요청한다. 채널은 서버가 정한다. 입장 완료 상태에서 대기 중인 요청이 없을 때만 보낸다.
	// - 응답 전: 이전 맵의 입장 상태를 유지한다. 주변 통지와 진행 중인 본인 이동은 그대로 처리한다.
	//   서버가 이 요청 뒤의 패킷을 대상 맵에서 읽어 거절하므로 StartSelfMove·StopSelfMove는 false를 돌려준다.
	// - 성공 응답: Loading으로 넘어가며 이전 맵의 관찰 목록과 이동 상태를 비운다. 이후는 첫 입장과 같다.
	// - 거절 응답: 대기만 풀린다(GetWorldEntry().IsMovePending()이 false). 이전 맵의 상태는 그대로다.
	[[nodiscard]]
	bool RequestWorldMove(std::uint32_t mapId) noexcept;
	const GameClientLib::ObservedObjectUMap& GetObservedObjects() const noexcept
	{
		return m_observedObjects.GetObjects();
	}
	const GameClientLib::CWorldEntryState& GetWorldEntry() const noexcept
	{
		return m_worldEntry;
	}
	ELoginState GetLoginState() const noexcept
	{
		return m_loginState.GetState();
	}
	const SCharacterData& GetCharacterData() const noexcept
	{
		return m_loginState.GetData();
	}

protected:
	GameClientLib::CSkillState m_skillState;
	// 요청 번호(requestId)는 ReqSkill에 실은 값이고 ResSkill이 그대로 돌려준다. 요청과 응답을 1:1로 맞출 때 쓴다.
	virtual void onSelfSkillCast(std::uint32_t /*requestId*/, std::uint32_t, GameCoreLib::Geometry::SCoord2D,
		GameCoreLib::Geometry::SCoord2D) noexcept {}
	virtual void onSelfSkill(std::uint32_t, GameCoreLib::Geometry::SCoord2D, GameCoreLib::Geometry::SCoord2D) noexcept {}
	virtual void onSelfSkillCastOrigin(std::uint32_t, GameCoreLib::Geometry::SCoord2D) noexcept {}
	virtual void onSkillResponse(GameData::EResultCode, std::uint32_t /*requestId*/, std::uint32_t) noexcept {}
	virtual void onObservedSkillCast(std::uint64_t, std::uint32_t, GameCoreLib::Geometry::SCoord2D,
		GameCoreLib::Geometry::SCoord2D) noexcept {}
	virtual void onObservedSkill(std::uint64_t, std::uint32_t, GameCoreLib::Geometry::SCoord2D, GameCoreLib::Geometry::SCoord2D) noexcept {}
	// 맞은 대상의 체력을 바꾼 뒤 부른다. 대상이 본인일 때도 부른다.
	virtual void onObservedSkillHit(std::uint64_t /*casterId*/, std::uint32_t /*skillId*/, std::uint64_t /*targetId*/,
		std::uint32_t /*damage*/, std::uint32_t /*hp*/) noexcept {}
	double GetMoveSpeedCmPerSecond() const noexcept
	{
		return m_characterMoveSpeedCmPerSecond;
	}
	std::optional<GameCoreLib::Geometry::SCoord2D> GetObservedNextPoint(std::uint64_t id) const noexcept
	{
		return m_observedObjects.GetNextPoint(id);
	}
	// 피해가 아닌 체력 변경이다. 같은 대상을 때린 횟수나 피해 숫자에 포함하지 않는다.
	virtual void onHpChanged(std::uint64_t, std::uint32_t) noexcept
	{
	}
	virtual void onObservedPosition(std::uint64_t, double, double, bool) noexcept
	{
	}
	virtual void onObservedSpawn(std::uint64_t, const GameClientLib::SObservedObject&) noexcept
	{
	}
	virtual void onObservedDespawn(std::uint64_t) noexcept
	{
	}
	virtual void onObservedClear() noexcept
	{
	}
	// 서버 시야 통지가 보이는 목록과 모순될 때 공통 처리 뒤에 부른다. 처리 결과는 바꾸지 않고 알리기만 한다.
	// 월드 입장 전(AcceptsNearby가 false)이라 무시하는 통지는 알리지 않는다.
	virtual void onObservedInconsistency(GameClientLib::EObservedInconsistency, std::uint64_t) noexcept
	{
	}
	// 보이는 객체의 이동 시작·NotiMoveStop을 적용한 뒤 부른다. simulated는 적용 직전까지 시뮬레이션한 좌표,
	// notified는 통지 좌표(출발·정지 좌표)다. isStop은 NotiMoveStop인지다.
	virtual void onObservedCorrection(std::uint64_t, GameCoreLib::Geometry::SCoord2D, GameCoreLib::Geometry::SCoord2D, bool) noexcept
	{
	}
	// ReqMoveStart를 보낸 직후 부른다. 꺾이는 점에서 다음 구간을 보낼 때도 부른다. 응답은 요청마다 하나씩 온다.
	virtual void onMoveStartRequested() noexcept
	{
	}
	// 이동 시작 응답을 공통 처리(미응답 수 감소)한 뒤 부른다.
	virtual void onMoveStartResponse(GameData::EResultCode) noexcept
	{
	}
	// 이동 정지 응답을 공통 처리(미응답 수 감소)한 뒤 부른다.
	virtual void onMoveStopResponse(GameData::EResultCode) noexcept
	{
	}
	// 내 체력이 0이 되어 이동, 시전, 접근을 끝낸 뒤 한 번 부른다.
	virtual void onSelfDeath() noexcept
	{
	}
	// 부활 응답을 공통 처리한 뒤 부른다. 성공이면 살아났고, 다른 맵의 마을에서 부활했으면 GetWorldEntry()가 그 맵의 Loading이다.
	virtual void onReviveResponse(GameData::EResultCode) noexcept
	{
	}
	// 내 캐릭터의 보정 통지를 공통 처리한 뒤 부른다. before는 적용 전 로컬 위치, synced는 서버 위치다.
	// isApplied는 실제로 위치를 고쳤는지다. 미응답 요청이 1건일 때만 고친다.
	virtual void onSelfMoveSync(GameCoreLib::Geometry::SCoord2D, GameCoreLib::Geometry::SCoord2D, bool) noexcept
	{
	}
	virtual void onGameDisconnected(bool wasConnected, DWORD error) noexcept = 0;

private:
	void onDisconnect(bool wasConnected, DWORD error) noexcept override final;
	void resetSelfMovement() noexcept;
	void startSelfDeath() noexcept;
	// 떠난 맵에서 가지고 있던 것(본인 이동, 시전, 보이는 객체)을 비운다. 다른 맵을 불러오기 시작할 때 부른다.
	void clearMapState() noexcept;
	bool startSelfMove(double x, double y, bool isHeld) noexcept;
	// start에서 destination까지 한 구간의 이동을 요청한다. 두 점은 정수 cm다.
	bool requestMoveStart(GameCoreLib::Geometry::SCoord2D start, GameCoreLib::Geometry::SCoord2D destination) noexcept;
	bool updateApproach(std::uint32_t skillId, std::uint64_t targetId, bool isStarting) noexcept;
	// 객체 하나의 생성·제거·이동 시작을 처리한다. 단일 통지와 목록 통지가 같이 쓴다. false면 잘못된 패킷이다.
	[[nodiscard]]
	bool applySpawn(const SObjectData& object) noexcept;
	void applyDespawn(std::uint64_t netEntityId) noexcept;
	[[nodiscard]]
	bool applyMoveStart(const SMoveStartData& move) noexcept;
	[[nodiscard]]
	std::optional<GameCoreLib::Geometry::SCoord2D> findObservedPosition(std::uint64_t id) const noexcept;
	// 본인이나 보이는 객체의 체력을 바꾼다. 둘 다 아니면 false다.
	[[nodiscard]]
	bool setHp(std::uint64_t id, std::uint32_t hp) noexcept;

private:
	struct SApproach
	{
		std::uint32_t m_skillId;
		std::uint64_t m_targetId;
		double m_refreshRemainingSeconds;
	};
	std::optional<SApproach> m_approach;
	double m_approachMarginCm{};
	double m_approachHoldIntervalSeconds{};
	std::optional<GameClientLib::CSelfMovement> m_selfMovement;
	// 마지막 이동의 최종 목적지다. 도착한 뒤에도 남아 있고, 정지하거나 거절되면 비운다.
	std::optional<GameCoreLib::Geometry::SCoord2D> m_lastMoveDestination;
	std::size_t m_pendingMoves{};
	std::uint32_t m_selfHp{};
	std::uint32_t m_selfMaxHp{};
	bool m_isSelfDead{};
	bool m_isRevivePending{};
	// 죽은 것을 안 시각이다. 부활이 거절되면 그때로 바꾼다. 부활 대기 시간과 자동 부활 시간을 여기서부터 잰다.
	std::chrono::steady_clock::time_point m_reviveTimerStart{};
	std::uint32_t m_lastSkillRequestId{};
	double m_characterMoveSpeedCmPerSecond{};
	const GameCoreLib::Navigation::CNavMesh* m_pNavMesh{};
	GameClientLib::CLoginState m_loginState;
	GameClientLib::CWorldEntryState m_worldEntry;
	GameClientLib::CObservedObjects m_observedObjects;
