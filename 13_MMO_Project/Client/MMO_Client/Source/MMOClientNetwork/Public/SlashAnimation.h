#pragma once

#include "Components/ActorComponent.h"
#include "SlashAnimation.generated.h"

// 자기 캐릭터와 관찰 캐릭터가 같은 단발 모션을 재생한다.
UCLASS()
class MMOCLIENTNETWORK_API USlashAnimation final : public UActorComponent
{
	GENERATED_BODY()
public:
	USlashAnimation();
	void Play(FVector Direction);
	void UpdateSpeed(double Speed);
private:
	void ResumeLocomotion();
	UPROPERTY()
	TObjectPtr<class UAnimSequence> Attack;
	UPROPERTY()
	TObjectPtr<class USkeletalMeshComponent> Mesh;
	FTimerHandle EndTimer;
	double MovementSpeed = 0.;
};
