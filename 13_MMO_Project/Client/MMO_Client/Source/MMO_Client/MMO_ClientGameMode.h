// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "MMO_ClientGameMode.generated.h"

/**
 *  Simple Game Mode for a top-down perspective game
 *  Sets the default gameplay framework classes
 *  Check the Blueprint derived class for the set values
 */
UCLASS(abstract)
class AMMO_ClientGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:

	/** Constructor */
	AMMO_ClientGameMode();
};

// 월드 입장 확인 전에 템플릿 Pawn이나 이동 컨트롤러를 만들지 않는다.
UCLASS()
class AMMOEntryGameMode final : public AGameModeBase
{
	GENERATED_BODY()
public:
	AMMOEntryGameMode();
	virtual void PostLogin(APlayerController* NewPlayer) override;
	virtual void Tick(float DeltaSeconds) override;

private:
	TWeakObjectPtr<class AMMOSelfCharacter> Self;
	bool bSpawnAttempted = false;
	// 바닥이나 메시가 아직 없어 스폰을 미룬 것을 이미 알렸는가. 다음 Tick에 다시 시도한다.
	bool bSpawnUnavailableReported = false;
};



