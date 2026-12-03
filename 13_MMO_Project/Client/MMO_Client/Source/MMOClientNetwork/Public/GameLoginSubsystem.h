#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Templates/PimplPtr.h"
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
	bool SubmitLoginId(const FString& Id);
	EGameLoginPhase GetLoginPhase() const;
	bool GetSelfSpawn(const UWorld* World, uint64& Id, int32& X, int32& Y) const;
	bool StartSelfMove(const UWorld* World, double X, double Y, bool bHeldSample);
	void StopSelfMove(const UWorld* World);
	bool GetSelfMotion(const UWorld* World, double& X, double& Y, double& VX, double& VY) const;
	virtual void Deinitialize() override;

private:
	bool CanMove(const UWorld* World) const;
	void CloseSession();
	double MovementAccumulator = 0.0;
	bool bMovementConfigured = false;
	TPimplPtr<class FNearbyActors> Nearby;
	bool TickSession(float DeltaSeconds);
	GameLoginBridge::ILogin* Session = nullptr;
	FTSTicker::FDelegateHandle TickHandle;
	bool bStartFailed = false;
	uint32 TravelMapId = 0;
	uint64 TravelInstanceId = 0;
	FString TravelTicket;
	TWeakObjectPtr<UWorld> CompletionWorld;
};
