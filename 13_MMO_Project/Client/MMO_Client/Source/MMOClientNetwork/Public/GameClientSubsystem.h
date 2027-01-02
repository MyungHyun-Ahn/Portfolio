#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Templates/PimplPtr.h"
#include "MMOUiString.h"
#include "GameClientSubsystem.generated.h"

namespace GameClientLib
{
	class IGameClient;
}

enum class EGameSessionPhase : uint8
{
	Idle, Connecting, Waiting, Rejected, Failed, Accepted
};

// 연결은 화면이 아니라 GameInstance에 귀속된다. PIE 인스턴스마다 별도로 정리한다.
UCLASS()
class MMOCLIENTNETWORK_API UGameClientSubsystem final : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	// 화면 문자열을 String 표에서 현재 언어로 찾는다. 처음 부를 때 클라이언트 게임 데이터를 로드한다.
	// 언어는 -MMOLanguage=ko|en, 없으면 Game.ini [MMO] Language, 그것도 없으면 한국어다.
	// 데이터를 읽지 못했으면 키 번호(#1001)를 돌려준다.
	static FText GetText(EMMOUiString Key);
	static EMMOLanguage GetLanguage();
	// 실행 중에 언어를 바꾼다. 이후의 GetText와 서버 이름이 새 언어를 쓰고, 다음 실행을 위해 Game.ini에 저장한다.
	static void SetLanguage(EMMOLanguage Language);
	// 로그인 화면 서버 목록(ServerList 테이블, ServerId 오름차순). 처음 부를 때 클라이언트 게임 데이터를 로드한다.
	int32 GetServerCount();
	bool GetServer(int32 Index, uint32& OutServerId, FString& OutName);
	// 시험용 -MMOGamePort=<포트>가 있으면 ServerId 대신 127.0.0.1:<포트>로 접속한다.
	bool StartLogin(const FString& Id, uint32 ServerId);
	EGameSessionPhase GetSessionPhase() const;
	bool HasWorldEntryFailed() const { return bEntryFailed; }
	bool HasPaintedTravelCover() const;
	void BeginCoverFadeOnSelfView(const UWorld* World, uint64 EntityId);
	void FailWorldEntry();
	bool GetSelfSpawn(const UWorld* World, uint64& Id, int32& X, int32& Y) const;
	bool GetSelfHp(const UWorld* pWorld, uint32& outHp, uint32& outMaxHp) const;
	// 본인이 죽어 있는 월드에서만 true다. 다른 월드나 부활 후에는 출력값을 쓰지 않는다.
	bool GetReviveState(const UWorld* pWorld, uint32& outTownSeconds, uint32& outAutoSeconds, bool& outIsPending) const;
	[[nodiscard]]
	bool RequestRevive(const UWorld* pWorld, bool useItem);
	TSharedPtr<class SWidget> GetSelfDamageRows(const UWorld* pWorld) const;
	bool StartSelfMove(const UWorld* World, double X, double Y, bool bHeldSample);
	bool RequestSkill(const UWorld* World, uint32 SkillId, uint64 Target, FVector2D Aim);
	bool RequestSkillOrApproach(const UWorld* World, uint32 SkillId, uint64 Target);
	void CancelApproach(const UWorld* World);
	class ANearbyMonster* FindApproachTarget(const UWorld* World) const;
	TOptional<float> SelfCastProgress(const UWorld* World) const;
	float SkillReadyFraction(const UWorld* World, uint32 SkillId) const;
	void StopSelfMove(const UWorld* World);
	void DrawSkillAreas(const UWorld* World, class ULineBatchComponent& Lines, double FloorZ) const;
	// 내 캐릭터가 앞으로 지날 점들이다. 마지막이 최종 목적지다. 멈춰 있으면 비어 있다.
	TArray<FVector2D> GetSelfPath(const UWorld* World) const;
	bool GetSelfMotion(const UWorld* World, double& X, double& Y, double& VX, double& VY) const;
	// 입장을 마친 맵에서 MapId 맵으로 옮기기를 요청한다. 승인되면 그 맵의 레벨을 열고 첫 입장과 같은 순서로 들어간다.
	// 거절되면 지금 맵에 그대로 있고 event=world_move_rejected를 남긴다. 응답 전에는 다시 요청할 수 없다.
	bool RequestWorldMove(const UWorld* World, uint32 MapId);
	virtual void Deinitialize() override;

private:
	bool IsGameplayReady(const UWorld* World) const;
	// World가 지금 입장해 있는 맵의 월드이고 세션이 살아 있는가. 이동 설정 성공 여부는 보지 않는다.
	bool IsEnteredWorld(const UWorld* World) const;
	static bool EnsureGameData();
	// 스킬 연출 에셋을 모두 읽어 둔다. 첫 발동에서 동기 로드(에디터는 Niagara 컴파일 대기까지)로 프레임이 멈추면
	// 그 시간이 다음 틱에 한꺼번에 흘러 짧은 연출이 거의 보이지 않는다. 처음 입장할 때 한 번만 한다.
	void PreloadSkillAssets();
	// 미리 읽은 스킬 연출 에셋. GameInstance가 끝날 때까지 메모리에 둔다.
	UPROPERTY(Transient)
	TArray<TObjectPtr<UObject>> SkillAssets;
	bool bSkillAssetsPreloaded = false;
	void CloseSession();
	void ShowCover();
	void RemoveCover();
	TSharedPtr<class SWorldTransitionCover> Cover;
	TWeakObjectPtr<class UGameViewportClient> CoverViewport;
	TWeakObjectPtr<UWorld> DepartureWorld;
	bool bAwaitingCover = false;
	bool bEntryFailed = false;
	bool bFading = false;
	float FadeSeconds = 0.f;
	bool bMovementConfigured = false;
	TPimplPtr<class FNearbyActors> Nearby;
	bool TickSession(float DeltaSeconds);
	GameClientLib::IGameClient* Session = nullptr;
	uint32 SessionServerId = 0;
	FTSTicker::FDelegateHandle TickHandle;
	bool bStartFailed = false;
	uint32 TravelMapId = 0;
	uint64 TravelInstanceId = 0;
	// 응답을 기다리는 맵 간 이동의 대상 맵. 0이면 대기 중이 아니다.
	uint32 PendingMoveMapId = 0;
	FString TravelTicket;
	TWeakObjectPtr<UWorld> EnteredWorld;
};
