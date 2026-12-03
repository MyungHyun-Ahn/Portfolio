public:
	void StepNearbyMovement() noexcept
	{
		m_observedObjects.Step(m_moveSpeed, m_tickSeconds, [this](auto id, auto p) { onObservedPosition(id, p.m_xCm, p.m_yCm, false); });
	}
	bool ConfigureSelfMovement(double speed, double seconds, int minX, int minY, int maxX, int maxY) noexcept;
	// 로드된 클라이언트 테이블에서 이동 속도와 현재 맵의 경계를 읽어 위 함수로 설정한다. 입장 대기(Loading) 중에만 성공한다.
	// 테이블 묶음(CGameDataTables)은 프로세스에 하나만 둘 수 있으므로 앱이 시작할 때 한 번 로드해 끝까지 들고 있어야 한다.
	[[nodiscard]]
	bool ConfigureSelfMovement(double tickSeconds) noexcept;
	// isHeld는 누르고 있는 동안의 주기 전송이다. 이전 이동 요청의 응답이 모두 오기 전에는 보내지 않는다(016).
	// 클릭 한 번(isHeld가 false)은 응답을 기다리지 않고 보낸다.
	bool StartSelfMove(double x, double y, bool isHeld) noexcept;
	bool StopSelfMove() noexcept;
	EMovementStep StepSelfMovement() noexcept { return m_selfMovement ? m_selfMovement->Step() : EMovementStep::Idle; }
	std::size_t GetPendingMoveCount() const noexcept { return m_pendingMoves; }
	const std::optional<CClientMovement>& GetSelfMovement() const noexcept { return m_selfMovement; }
	using ELoginState = CLoginResponse::EState;

	[[nodiscard]]
	bool ReqLogin(const std::wstring& loginId) noexcept;
	[[nodiscard]] bool ReqWorldMoveCompletion() noexcept;
	const CObservedObjects::Objects& GetObservedObjects() const noexcept { return m_observedObjects.GetObjects(); }
	const CWorldMoveResponse& GetWorldMove() const noexcept { return m_worldMove; }
	ELoginState GetLoginState() const noexcept { return m_login.GetState(); }
	const SCharacterData& GetCharacterData() const noexcept { return m_login.GetData(); }

protected:
	double GetMoveSpeed() const noexcept { return m_moveSpeed; }
	std::optional<GameCoreLib::SCoord2D> GetObservedDestination(std::uint64_t id) const noexcept { return m_observedObjects.GetDestination(id); }
	virtual void onObservedPosition(std::uint64_t, double, double, bool) noexcept {}
	virtual void onObservedSpawn(std::uint64_t, const SObservedObject&) noexcept {}
	virtual void onObservedDespawn(std::uint64_t) noexcept {}
	virtual void onObservedClear() noexcept {}
	virtual void onGameDisconnected(bool wasConnected, DWORD error) noexcept = 0;

private:
	void onDisconnect(bool wasConnected, DWORD error) noexcept override final;
	void ResetWorldMovement() noexcept;

private:
	std::optional<CClientMovement> m_selfMovement;
	std::optional<GameCoreLib::SCoord2D> m_lastMoveDestination;
	std::size_t m_pendingMoves{};
	double m_moveSpeed{}, m_tickSeconds{};
	int m_minX{}, m_minY{}, m_maxX{}, m_maxY{};
	CLoginResponse m_login;
	CWorldMoveResponse m_worldMove;
	CObservedObjects m_observedObjects;
