#pragma once

#include "Components/ActorComponent.h"
#include "SlashAnimation.generated.h"

// 자기 캐릭터와 관찰 캐릭터가 베기와 사망 동작을 함께 재생한다.
UCLASS()
class MMOCLIENTNETWORK_API USlashAnimation final : public UActorComponent
{
	GENERATED_BODY()
public:
	USlashAnimation();
	void Play(FVector Direction);
	void UpdateSpeed(double Speed);

	void SetDead(bool isDead, bool isSpawn = false);
	bool IsDead() const
	{
		return m_isDead;
	}

private:
	void ResumeLocomotion();

	void advanceFall(class USkinnedMeshComponent* pMesh, float deltaSeconds, bool);
	void applyFall(float progress);

private:
	UPROPERTY()
	TObjectPtr<class UAnimSequence> m_pDeath;
	FTransform m_standingTransform;
	float m_fallSeconds = 0.f;
	bool m_isDead = false;

	UPROPERTY()
	TObjectPtr<class UAnimSequence> Attack;
	UPROPERTY()
	TObjectPtr<class USkeletalMeshComponent> Mesh;
	FTimerHandle EndTimer;
	double MovementSpeed = 0.;
};
