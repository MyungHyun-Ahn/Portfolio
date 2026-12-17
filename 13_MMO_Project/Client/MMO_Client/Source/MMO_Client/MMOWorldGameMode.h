#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "MMOWorldGameMode.generated.h"

// 월드 입장 확인 전에 템플릿 Pawn이나 이동 컨트롤러를 만들지 않는다.
UCLASS()
class AMMOWorldGameMode final : public AGameModeBase
{
	GENERATED_BODY()
public:
	AMMOWorldGameMode();
	virtual void PostLogin(APlayerController* NewPlayer) override;
	virtual void Tick(float DeltaSeconds) override;

private:
	TWeakObjectPtr<class AMMOSelfCharacter> Self;
	bool bSpawnAttempted = false;
	// 바닥이나 메시가 아직 없어 스폰을 미룬 것을 이미 알렸는가. 다음 Tick에 다시 시도한다.
	bool bSpawnUnavailableReported = false;
};
