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
	friend class AMMOEntryGameMode;
	UPROPERTY(VisibleInstanceOnly, Category="MMO")
	uint64 NetEntityId = 0;
};
