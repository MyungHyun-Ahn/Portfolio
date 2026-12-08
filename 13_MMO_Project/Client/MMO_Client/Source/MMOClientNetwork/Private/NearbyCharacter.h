#pragma once

#include "GameFramework/Actor.h"
#include "NearbyCharacter.generated.h"

class UTextRenderComponent;

// 주변 표시는 Pawn이 아니며 컨트롤러와 입력을 소유하지 않는다.
UCLASS()
class ANearbyCharacter final : public AActor
{
	GENERATED_BODY()
public:
	ANearbyCharacter();
	void SetNickname(const wchar_t* Nickname);
	void ApplyMovement(double X, double Y, bool bCorrection, double VX, double VY);
	void ResetMovement(const FVector& Position);
	virtual void Tick(float DeltaSeconds) override;
private:
	UPROPERTY()
	TObjectPtr<class USlashAnimation> SlashAnimation;
	UPROPERTY()
	TObjectPtr<USkeletalMeshComponent> Body;
	FVector MovementTarget = FVector::ZeroVector;
	FVector CorrectionOffset = FVector::ZeroVector;
	float RemainingSeconds = 0.f;
	UPROPERTY()
	TObjectPtr<UTextRenderComponent> NameLabel;
};
