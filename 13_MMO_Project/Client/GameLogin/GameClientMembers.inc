public:
	using ELoginState = CLoginResponse::EState;

	[[nodiscard]]
	bool ReqLogin(const std::wstring& loginId) noexcept;
	[[nodiscard]] bool ReqWorldMoveCompletion() noexcept;
	const CObservedObjects::Objects& GetObservedObjects() const noexcept { return m_observedObjects.GetObjects(); }
	const CWorldMoveResponse& GetWorldMove() const noexcept { return m_worldMove; }
	ELoginState GetLoginState() const noexcept { return m_login.GetState(); }
	const SCharacterData& GetCharacterData() const noexcept { return m_login.GetData(); }

protected:
	virtual void onObservedSpawn(std::uint64_t, const SObservedObject&) noexcept {}
	virtual void onObservedDespawn(std::uint64_t) noexcept {}
	virtual void onObservedClear() noexcept {}
	virtual void onGameDisconnected(bool wasConnected, DWORD error) noexcept = 0;

private:
	void onDisconnect(bool wasConnected, DWORD error) noexcept override final;

private:
	CLoginResponse m_login;
	CWorldMoveResponse m_worldMove;
	CObservedObjects m_observedObjects;
