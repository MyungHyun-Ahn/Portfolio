public:
	// 경과 시간(초)만큼 진행한다. 서버 틱과 같을 필요가 없다(CClientMovement 참고).
	void StepNearbyMovement(double deltaSeconds) noexcept
	{
		m_observedObjects.Step(m_moveSpeedCmPerSecond, deltaSeconds, [this](std::uint64_t id, GameCoreLib::SCoord2D position)
			{
				onObservedPosition(id, position.m_xCm, position.m_yCm, false);
			});
	}
	bool ConfigureSelfMovement(double speedCmPerSecond, int minXCm, int minYCm, int maxXCm, int maxYCm) noexcept;
	// 로드된 클라이언트 테이블에서 이동 속도와 현재 맵의 경계를 읽어 위 함수로 설정한다. 입장 대기(Loading) 중에만 성공한다.
	// 테이블 묶음(CGameDataTables)은 프로세스에 하나만 둘 수 있으므로 앱이 시작할 때 한 번 로드해 끝까지 들고 있어야 한다.
	[[nodiscard]]
	bool ConfigureSelfMovement() noexcept;
	// isHeld는 누르고 있는 동안의 주기 전송이다. 이전 이동 요청의 응답이 모두 오기 전에는 보내지 않는다(016).
	// 클릭 한 번(isHeld가 false)은 응답을 기다리지 않고 보낸다.
	bool StartSelfMove(double x, double y, bool isHeld) noexcept;
	bool StopSelfMove() noexcept;
	EMovementStep StepSelfMovement(double deltaSeconds) noexcept
	{
		return m_selfMovement ? m_selfMovement->Step(deltaSeconds) : EMovementStep::Idle;
	}
	std::size_t GetPendingMoveCount() const noexcept
	{
		return m_pendingMoves;
	}
	const std::optional<CClientMovement>& GetSelfMovement() const noexcept
	{
		return m_selfMovement;
	}
	using ELoginState = CLoginResponse::EState;

	[[nodiscard]]
	bool ReqLogin(const std::wstring& loginId) noexcept;
	[[nodiscard]]
	bool ReqWorldMoveCompletion() noexcept;
	const ObservedObjectUMap& GetObservedObjects() const noexcept
	{
		return m_observedObjects.GetObjects();
	}
	const CWorldMoveResponse& GetWorldMove() const noexcept
	{
		return m_worldMove;
	}
	ELoginState GetLoginState() const noexcept
	{
		return m_login.GetState();
	}
	const SCharacterData& GetCharacterData() const noexcept
	{
		return m_login.GetData();
	}

protected:
	double GetMoveSpeedCmPerSecond() const noexcept
	{
		return m_moveSpeedCmPerSecond;
	}
	std::optional<GameCoreLib::SCoord2D> GetObservedDestination(std::uint64_t id) const noexcept
	{
		return m_observedObjects.GetDestination(id);
	}
	virtual void onObservedPosition(std::uint64_t, double, double, bool) noexcept
	{
	}
	virtual void onObservedSpawn(std::uint64_t, const SObservedObject&) noexcept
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
	virtual void onObservedInconsistency(EObservedInconsistency, std::uint64_t) noexcept
	{
	}
	// 보이는 객체의 NotiMoveStart·NotiMoveStop을 적용한 뒤 부른다. simulated는 적용 직전까지 시뮬레이션한 좌표,
	// notified는 통지 좌표(출발·정지 좌표)다. isStop은 NotiMoveStop인지다.
	virtual void onObservedCorrection(std::uint64_t, GameCoreLib::SCoord2D, GameCoreLib::SCoord2D, bool) noexcept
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
	// 내 캐릭터의 보정 통지를 공통 처리한 뒤 부른다. before는 적용 전 로컬 위치, synced는 서버 위치다.
	// isApplied는 실제로 위치를 고쳤는지다. 미응답 요청이 1건일 때만 고친다.
	virtual void onSelfMoveSync(GameCoreLib::SCoord2D, GameCoreLib::SCoord2D, bool) noexcept
	{
	}
	virtual void onGameDisconnected(bool wasConnected, DWORD error) noexcept = 0;

private:
	void onDisconnect(bool wasConnected, DWORD error) noexcept override final;
	void resetWorldMovement() noexcept;
	[[nodiscard]]
	std::optional<GameCoreLib::SCoord2D> findObservedPosition(std::uint64_t id) const noexcept;

private:
	std::optional<CClientMovement> m_selfMovement;
	std::optional<GameCoreLib::SCoord2D> m_lastMoveDestination;
	std::size_t m_pendingMoves{};
	double m_moveSpeedCmPerSecond{};
	int m_minXCm{};
	int m_minYCm{};
	int m_maxXCm{};
	int m_maxYCm{};
	CLoginResponse m_login;
	CWorldMoveResponse m_worldMove;
	CObservedObjects m_observedObjects;
