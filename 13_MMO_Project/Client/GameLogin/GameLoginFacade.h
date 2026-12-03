#pragma once

namespace GameLoginBridge
{
	enum class EPhase
	{
		Idle,
		Connecting,
		Waiting,
		Rejected,
		Failed,
		Accepted
	};

	// 모든 호출과 해제는 Tick을 소유한 앱 스레드에서 한다.
	class INearbyActors
	{
	public:
		virtual void Spawn(unsigned long long id, int x, int y, const wchar_t* pNickname) = 0;
		virtual void Despawn(unsigned long long id) = 0;
		virtual void Move(unsigned long long id, double x, double y, bool isCorrection, double vx, double vy) = 0;
		virtual void Clear() = 0;

	protected:
		~INearbyActors() = default;
	};

	class ILogin
	{
	public:
		virtual ~ILogin() = default;
		virtual bool Submit(const wchar_t* pId) noexcept = 0;
		virtual void Tick(INearbyActors* pNearby) noexcept = 0;
		virtual bool GetApprovedWorld(unsigned int& outMapId, unsigned long long& outInstanceId) const noexcept = 0;
		// 클라이언트 게임 데이터를 한 번 로드해 세션이 끝날 때까지 들고 있다. 이미 로드했으면 true다.
		virtual bool LoadGameData(const wchar_t* pClientDataRoot) noexcept = 0;
		virtual bool ConfigureMovement(unsigned int mapId, double tickSeconds) noexcept = 0;
		virtual bool StartSelfMove(double x, double y, bool isHeld) noexcept = 0;
		virtual bool StopSelfMove() noexcept = 0;
		virtual void StepMovement(INearbyActors* pNearby) noexcept = 0;
		virtual unsigned long long GetPendingMoveCount() const noexcept = 0;
		virtual bool GetSelfMotion(double& outX, double& outY, double& outVx, double& outVy) const noexcept = 0;
		virtual bool RequestCompletion() noexcept = 0;
		virtual EPhase GetPhase() const noexcept = 0;
		virtual unsigned long long GetCharacterId() const noexcept = 0;
		virtual unsigned int GetLastLogoutMap() const noexcept = 0;
		virtual bool GetSelfSpawn(unsigned long long& outId, int& outX, int& outY) const noexcept = 0;
	};

	[[nodiscard]]
	ILogin* Create(unsigned short port) noexcept;
	void Destroy(ILogin* pLogin) noexcept;
}
