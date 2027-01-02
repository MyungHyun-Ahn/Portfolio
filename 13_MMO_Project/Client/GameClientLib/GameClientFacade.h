#pragma once

#include <cstdint>
#include "GameDataEnums.h"

namespace GameClientLib
{
	enum class ELoginPhase
	{
		Idle,
		Connecting,
		Waiting,
		Rejected,
		Failed,
		Accepted
	};

	enum class EAreaShape { Circle, Cone, Rectangle };
	struct SSkillArea
	{
		EAreaShape shape;
		double x, y, dx, dy, radius, halfAngleRadians, halfWidth, length;
	};
	[[nodiscard]] bool GetSkill(unsigned int skill, unsigned int& name, unsigned int& cooldownMs, unsigned int& castMs, unsigned int& projectileRadius) noexcept;
	[[nodiscard]] bool GetSkillArea(unsigned int skill, double x, double y, double aimX, double aimY, SSkillArea& out) noexcept;
	// Effect 표의 한 행이다. 경로(/Game/...)는 게임 데이터를 내릴 때까지 유효하다. 빔 끝 파라미터가 없으면 beamEndParam은 nullptr이다.
	struct SEffect
	{
		const char* assetPath;
		float offsetZCm;
		float scaleX, scaleY, scaleZ;
		float playbackRate;
		unsigned int displayMs;
		float artRadiusCm, artLengthCm, artWidthCm;
		const char* beamEndParam;
	};
	[[nodiscard]] bool GetEffect(unsigned int effectId, SEffect& out) noexcept;
	// 스킬의 연출. 이펙트 ID가 0이면 그 연출이 없고, 객체 재질 경로가 표에 없으면 nullptr이다.
	[[nodiscard]] bool GetSkillEffects(unsigned int skill, unsigned int& castEffectId, unsigned int& activateEffectId,
		unsigned int& objectEffectId, const char*& objectMaterialAssetPath) noexcept;
	// 스킬 연출이 쓰는 에셋 경로(Effect 표의 에셋, Skill 표의 객체 재질)를 하나씩 visit에 넘긴다. 같은 경로가 여러 번 올 수 있다.
	void VisitSkillAssetPaths(void (*visit)(const char* assetPath, void* context), void* context) noexcept;

	// 모든 호출과 해제는 Tick을 소유한 앱 스레드에서 한다.
	class IGameClientListener
	{
	public:
		// 주변 캐릭터가 보이기 시작했다.
		virtual void Spawn(unsigned long long id, int x, int y, const wchar_t* pNickname, unsigned int hp, unsigned int maxHp) = 0;
		// 주변 몬스터가 보이기 시작했다. 이름과 메시는 monsterId로 클라이언트 Monster 테이블에서 찾는다.
		// 사라질 때는 캐릭터와 같이 Despawn(id)가 온다.
		virtual void SpawnMonster(unsigned long long id, int x, int y, unsigned int monsterId, unsigned int hp, unsigned int maxHp) = 0;
		virtual void SpawnAreaEffect(unsigned long long id, unsigned int skillId, const SSkillArea& area) = 0;
		virtual void SpawnProjectile(unsigned long long id, int x, int y, unsigned long long caster, unsigned int skill) = 0;
		virtual void SkillRejected(unsigned int skill, unsigned int messageId) = 0;
		virtual void SkillHit(unsigned long long caster, unsigned int skill, unsigned long long target, unsigned int damage, unsigned int hp) = 0;
		// 피해 숫자 없이 체력만 갱신한다.
		virtual void HpChanged(unsigned long long id, unsigned int hp) = 0;
		virtual void Despawn(unsigned long long id) = 0;
		virtual void Move(unsigned long long id, double x, double y, bool isCorrection, double vx, double vy) = 0;
		virtual void SkillCastStarted(unsigned long long caster, unsigned int skill, double x, double y, double aimX, double aimY) = 0;
		virtual void SkillCastOriginChanged(unsigned long long caster, unsigned int skill, double x, double y) = 0;
		virtual void SkillActivated(unsigned long long caster, unsigned int skill, double x, double y, double aimX, double aimY) = 0;
		virtual void Clear() = 0;

	protected:
		~IGameClientListener() = default;
	};

	class IGameClient
	{
	public:
		virtual ~IGameClient() = default;
		virtual bool SubmitLogin(const wchar_t* pId) noexcept = 0;
		virtual void Tick(IGameClientListener* pNearby, double deltaSeconds) noexcept = 0;
		virtual bool GetApprovedWorld(unsigned int& outMapId, unsigned long long& outInstanceId) const noexcept = 0;
		virtual bool IsEntryRejected() const noexcept = 0;
		virtual bool ConfigureMovement(unsigned int mapId) noexcept = 0;
		virtual bool ConfigureApproach(double marginCm, double holdIntervalSeconds) noexcept = 0;
		virtual bool RequestSkillOrApproach(IGameClientListener* nearby, unsigned int skill, unsigned long long target) noexcept = 0;
		virtual void CancelApproach() noexcept = 0;
		virtual bool GetApproachTarget(unsigned long long& target) const noexcept = 0;
		virtual bool StartSelfMove(double x, double y, bool isHeld) noexcept = 0;
		virtual bool RequestSkill(IGameClientListener* nearby, unsigned int skill, unsigned long long target, int aimX,
			int aimY) noexcept = 0;
		virtual bool FindSkillTarget(unsigned int skill, double x, double y, unsigned long long& target) const noexcept = 0;
		virtual bool GetSelfCastProgress(double& outFraction) const noexcept = 0;
		virtual bool GetSkillCooldown(unsigned int skill, double& remain, double& total) const noexcept = 0;
		virtual bool GetSelfHp(unsigned int& outHp, unsigned int& outMaxHp) const noexcept = 0;
		// 본인이 죽어 있을 때만 true이며, 이때만 남은 시간과 요청 상태를 사용한다.
		virtual bool GetReviveState(unsigned int& outTownSeconds, unsigned int& outAutoSeconds, bool& outIsPending) const noexcept = 0;
		[[nodiscard]]
		virtual bool RequestRevive(bool useItem) noexcept = 0;
		virtual bool GetObservedHp(unsigned long long id, unsigned int& hp, unsigned int& maxHp) const noexcept = 0;
		virtual bool IsMoveLocked() const noexcept = 0;
		virtual bool StopSelfMove() noexcept = 0;
		// 경과 시간(초)만큼 본인과 주변 이동을 진행한다. 렌더 프레임마다 불러도 된다. deltaSeconds는 유한한 0 이상 값이어야 한다(호출자 계약).
		virtual void StepMovement(IGameClientListener* pNearby, double deltaSeconds) noexcept = 0;
		virtual unsigned long long GetPendingMoveCount() const noexcept = 0;
		// 내 캐릭터가 앞으로 지날 점들이다. 0번이 지금 가는 점이고 마지막이 최종 목적지다. 범위를 벗어나거나 멈춰 있으면 false다.
		virtual bool GetSelfPathPoint(unsigned int index, double& outX, double& outY) const noexcept = 0;
		virtual bool GetSelfMotion(double& outX, double& outY, double& outVx, double& outVy) const noexcept = 0;
		virtual bool RequestWorldMoveCompletion() noexcept = 0;
		// 입장을 마친 맵에서 mapId 맵으로 옮기기를 요청한다. 성공하면 GetApprovedWorld가 새 맵을 돌려주고 첫 입장과 같은 순서를 밟는다.
		// 거절되면 대기만 풀리고 지금 맵에 그대로 있는다. 대기 중에는 새 이동·정지 요청이 false다.
		virtual bool RequestWorldMove(unsigned int mapId) noexcept = 0;
		virtual bool IsWorldMovePending() const noexcept = 0;
		virtual ELoginPhase GetLoginPhase() const noexcept = 0;
		virtual unsigned long long GetCharacterId() const noexcept = 0;
		virtual unsigned int GetLastLogoutMap() const noexcept = 0;
		virtual bool GetSelfSpawn(unsigned long long& outId, int& outX, int& outY) const noexcept = 0;
	};

	// 클라이언트 게임 데이터(서버 목록 포함)를 프로세스에 한 번 로드한다. 이미 로드했으면 true다.
	[[nodiscard]]
	bool LoadGameData(const wchar_t* pClientDataRoot) noexcept;
	// 모든 세션을 없앤 뒤에 부른다.
	void UnloadGameData() noexcept;
	using ELanguage = GameData::Language;
	// GetText와 GetServer의 이름이 쓸 언어를 정한다. 기본은 Korean이다. Tick을 소유한 앱 스레드에서 부른다.
	void SetLanguage(ELanguage language) noexcept;
	[[nodiscard]]
	ELanguage GetLanguage() noexcept;
	// 로드한 String 테이블에서 stringId의 현재 언어 문자열(UTF-8)을 찾는다. 없는 키거나 로드 전이면 false다.
	// 문자열은 게임 데이터를 내릴 때까지 유효하다.
	[[nodiscard]]
	bool GetText(unsigned int stringId, const char*& outpText) noexcept;
	// 로드한 서버 목록의 index번째 행(ServerId 오름차순). 범위를 벗어나거나 로드 전이면 false다.
	// 문자열은 게임 데이터를 내릴 때까지 유효하다. 이름은 현재 언어의 UTF-8 문자열이다.
	[[nodiscard]]
	bool GetServer(unsigned int index, unsigned int& outServerId, const char*& outpName, const char*& outpIp,
		unsigned short& outPort) noexcept;

	// 로드한 Map 테이블에서 mapId의 레벨 패키지 경로(/Game/...)를 찾는다. 없거나 로드 전이면 false다.
	// 문자열은 게임 데이터를 내릴 때까지 유효하다.
	[[nodiscard]]
	bool GetMapLevel(unsigned int mapId, const char*& outpLevelAssetPath) noexcept;

	// 로드한 Monster 테이블에서 monsterId의 표시 정보를 찾는다. 없거나 로드 전이면 false다.
	// 이름은 String 표의 키로 돌려주므로 GetText로 현재 언어의 글자를 얻는다. 메시 경로(/Game/...)는 표에 비어 있으면 nullptr이다.
	// 문자열은 게임 데이터를 내릴 때까지 유효하다.
	[[nodiscard]]
	bool GetMonster(unsigned int monsterId, unsigned int& outNameStringId, const char*& outpMeshAssetPath,
		unsigned int& outScalePercent) noexcept;

	[[nodiscard]]
	IGameClient* CreateGameClient(const char* pIp, unsigned short port) noexcept;
	void DestroyGameClient(IGameClient* pClient) noexcept;
}
