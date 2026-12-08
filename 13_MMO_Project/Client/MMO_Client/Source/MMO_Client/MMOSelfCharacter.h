#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "MMOSelfCharacter.generated.h"

UCLASS()
class MMO_CLIENT_API AMMOSelfCharacter final : public ACharacter
{
	GENERATED_BODY()
public:
	AMMOSelfCharacter();
	void ApplyLook(double X, double Y);
	void UpdateLocomotion(double VX, double VY);
	void SetGameplayDebug(bool bEnabled);
	bool IsGameplayDebugEnabled() const { return bGameplayDebug; }
	void UpdateGameplayDebug(const TOptional<FVector2D>& Destination);
	uint64 GetNetEntityId() const { return NetEntityId; }
private:
	UPROPERTY()
	TObjectPtr<class USlashAnimation> SlashAnimation;
	bool bGameplayDebug = false;
	UPROPERTY(Transient)
	TObjectPtr<class ULineBatchComponent> DebugLines;
	UPROPERTY(VisibleAnywhere, Category="Camera")
	TObjectPtr<USceneComponent> CameraPivot;
	UPROPERTY(EditDefaultsOnly, Category="Camera")
	float YawSensitivity = 0.15f;
	UPROPERTY(EditDefaultsOnly, Category="Camera")
	float PitchSensitivity = 0.15f;
	UPROPERTY(EditDefaultsOnly, Category="Camera")
	float MinPitch = -56.f; // With the 24-degree framing offset, the arm tops out at 80 degrees.
	UPROPERTY(EditDefaultsOnly, Category="Camera")
	float MaxPitch = -10.f;
	friend class AMMOEntryGameMode;
	UPROPERTY(VisibleInstanceOnly, Category="MMO")
	uint64 NetEntityId = 0;
};
