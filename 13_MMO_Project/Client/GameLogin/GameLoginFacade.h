#pragma once

namespace GameLoginBridge
{
	enum class Phase { Idle, Connecting, Waiting, Rejected, Failed, Accepted };

	// 모든 호출과 해제는 Tick을 소유한 앱 스레드에서 한다.
	class INearbyActors
	{
	public:
		virtual void Spawn(unsigned long long id, int x, int y, const wchar_t* nickname) = 0;
		virtual void Despawn(unsigned long long id) = 0;
		virtual void Move(unsigned long long id, double x, double y, bool correction, double vx, double vy) = 0;
		virtual void Clear() = 0;
	protected:
		~INearbyActors() = default;
	};

	class ILogin
	{
	public:
		virtual ~ILogin() = default;
		virtual bool Submit(const wchar_t* pId) noexcept = 0;
		virtual void Tick(INearbyActors* nearby) noexcept = 0;
		virtual bool GetApprovedWorld(unsigned int& mapId, unsigned long long& instanceId) const noexcept = 0;
		virtual bool ConfigureMovement(const wchar_t* clientDataRoot, unsigned int mapId, double tickSeconds) noexcept = 0;
		virtual bool StartSelfMove(double x, double y) noexcept = 0;
		virtual bool StopSelfMove() noexcept = 0;
		virtual void StepMovement(INearbyActors* nearby) noexcept = 0;
		virtual unsigned long long GetPendingMoveCount() const noexcept = 0;
		virtual bool GetSelfMotion(double& x, double& y, double& vx, double& vy) const noexcept = 0;
		virtual bool RequestCompletion() noexcept = 0;
		virtual Phase GetPhase() const noexcept = 0;
		virtual unsigned long long GetCharacterId() const noexcept = 0;
		virtual unsigned int GetLastLogoutMap() const noexcept = 0;
		virtual bool GetSelfSpawn(unsigned long long& id, int& x, int& y) const noexcept = 0;
	};

	[[nodiscard]]
	ILogin* Create(unsigned short port) noexcept;
	void Destroy(ILogin* pLogin) noexcept;
}
