#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Templates/PimplPtr.h"
#include "MMOUiString.h"
#include "GameLoginSubsystem.generated.h"

namespace GameLoginBridge
{
	class ILogin;
}

enum class EGameLoginPhase : uint8
{
	Idle, Connecting, Waiting, Rejected, Failed, Accepted
};

// 연결은 화면이 아니라 GameInstance에 귀속된다. PIE 인스턴스마다 별도로 정리한다.
UCLASS()
class MMOCLIENTNETWORK_API UGameLoginSubsystem final : public UGameInstanceSubsystem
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
	bool SubmitLoginId(const FString& Id, uint32 ServerId);
	EGameLoginPhase GetLoginPhase() const;
	bool GetSelfSpawn(const UWorld* World, uint64& Id, int32& X, int32& Y) const;
	bool StartSelfMove(const UWorld* World, double X, double Y, bool bHeldSample);
	void StopSelfMove(const UWorld* World);
	bool GetSelfDestination(const UWorld* World, FVector2D& Destination) const;
	bool GetSelfMotion(const UWorld* World, double& X, double& Y, double& VX, double& VY) const;
	virtual void Deinitialize() override;

private:
	bool CanMove(const UWorld* World) const;
	static bool EnsureGameData();
	void CloseSession();
	bool bMovementConfigured = false;
	TPimplPtr<class FNearbyActors> Nearby;
	bool TickSession(float DeltaSeconds);
	GameLoginBridge::ILogin* Session = nullptr;
	uint32 SessionServerId = 0;
	FTSTicker::FDelegateHandle TickHandle;
	bool bStartFailed = false;
	uint32 TravelMapId = 0;
	uint64 TravelInstanceId = 0;
	FString TravelTicket;
	TWeakObjectPtr<UWorld> CompletionWorld;
};
