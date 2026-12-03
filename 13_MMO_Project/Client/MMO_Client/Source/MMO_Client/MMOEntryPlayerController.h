#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "MMOEntryPlayerController.generated.h"

UCLASS()
class AMMOEntryPlayerController final : public APlayerController
{
	GENERATED_BODY()
protected:
	virtual void SetupInputComponent() override;
	virtual void PlayerTick(float DeltaTime) override;
	virtual void OnUnPossess() override;
private:
	void PressDestination();
	void ReleaseDestination();
	void PressStop();
	void SampleDestination(bool bHeldSample);
	bool bHoldingDestination = false;
	double NextSampleTime = 0.0;
};
