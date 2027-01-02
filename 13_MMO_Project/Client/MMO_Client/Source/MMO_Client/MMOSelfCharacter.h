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
	void SetDead(bool isDead);
	void SetGameplayDebug(bool bEnabled);
	bool IsGameplayDebugEnabled() const { return bGameplayDebug; }
	// Path는 앞으로 지날 점들이다. 발밑부터 차례로 초록 선으로 잇는다.
	void UpdateGameplayDebug(const TArray<FVector2D>& Path);
	uint64 GetNetEntityId() const { return NetEntityId; }
private:
	UPROPERTY()
	TObjectPtr<class USlashAnimation> SlashAnimation;
	bool bGameplayDebug = false;
	UPROPERTY(Transient)
	TObjectPtr<class ULineBatchComponent> DebugLines;
	friend class AMMOWorldGameMode;
	UPROPERTY(VisibleInstanceOnly, Category="MMO")
	uint64 NetEntityId = 0;
};
