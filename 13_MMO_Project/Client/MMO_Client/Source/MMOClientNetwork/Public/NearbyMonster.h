#pragma once

#include "GameFramework/Actor.h"
#include "NearbyMonster.generated.h"

class USkeletalMesh;
class UStaticMeshComponent;
class UWidgetComponent;

// 주변 몬스터의 표시다. Pawn이 아니며 컨트롤러와 입력을 소유하지 않는다.
UCLASS(Config=Game)
class MMOCLIENTNETWORK_API ANearbyMonster final : public AActor
{
	GENERATED_BODY()
public:
	ANearbyMonster();
	// Monster 표의 값으로 겉모습을 정한다. Mesh가 nullptr이면 임시 도형으로 표시한다. Scale은 1이 메시 원래 크기다.
	void InitializeFromSpawn(uint64 Id, USkeletalMesh* Mesh, float Scale, const FText& Name, uint32 InitialHp, uint32 MaximumHp);
	uint64 GetEntityId() const { return EntityId; }
	uint32 GetHp() const { return Hp; }
	float GetHealthFraction() const { return MaxHp ? float(Hp) / MaxHp : 0.f; }
	FText GetHealthLabel() const;
	void SetHovered(bool bHovered);
	void BeginDespawn();
	void ApplyHit(uint32 Damage, uint32 NewHp);

	void ApplyMovement(double xCm, double yCm, bool isCorrection, double velocityXCmPerSecond, double velocityYCmPerSecond);

	void StartAttack(uint32 skillId, const FVector2D& aimOffsetCm);
	void ActivateAttack(uint32 skillId, const FVector2D& aimOffsetCm);

private:
	void Tick(float deltaSeconds) override;
	void updateMovementPosition();

	void faceAttack(const FVector2D& aimOffsetCm);
	[[nodiscard]]
	float getAttackDurationSeconds(const class UAnimationAsset* pAnimation) const;

	void updateLocomotion(double speedCmPerSecond);
	void advanceAnimationRange(class USkinnedMeshComponent*, float deltaSeconds, bool);

	void updatePresentation();
	void updateDamageRows(double nowSeconds);

private:
	FVector m_movementTargetCm = FVector::ZeroVector;
	FVector m_correctionOffsetCm = FVector::ZeroVector;
	float m_correctionRemainingSeconds = 0.f;

	uint64 EntityId = 0;
	uint32 Hp = 0;
	uint32 MaxHp = 0;
	FText DisplayName;
	UPROPERTY()
	TObjectPtr<class UBoxComponent> Selection;
	UPROPERTY(Config)
	float DamageNumberLifetimeSeconds;
	// 한 번에 온 여러 타(같은 대상의 연타)의 숫자를 차례로 띄우는 간격.
	UPROPERTY(Config)
	float DamageNumberIntervalSeconds;
	struct FDamageNumber
	{
		double HitTime;
		float OffsetX;
		TSharedRef<class STextBlock> Label;
	};
	TArray<FDamageNumber> DamageNumbers;
	TSharedPtr<class SVerticalBox> DamageRows;
	TSharedPtr<SVerticalBox> HealthPanel;

	// 스킬과 표시 동작만 연결한다. 시전 시간은 Skill 표에서 읽는다.
	UPROPERTY(Config)
	uint32 m_biteSkillId;
	UPROPERTY(Config)
	uint32 m_clawSkillId;

	UPROPERTY(Transient)
	TObjectPtr<class UAnimSequence> m_pIdleAnimation;
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> m_pRunAnimation;
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> m_pBiteAnimation;
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> m_pClawAnimation;
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> m_pDeathAnimation;
	UPROPERTY(Config)
	float m_corpseLifetimeSeconds;
	double m_corpseEndsAtSeconds = 0.;

	UPROPERTY()
	TObjectPtr<USkeletalMeshComponent> Body;
	UPROPERTY(Transient)
	TObjectPtr<USkeletalMeshComponent> HoverDepth;
	// 메시 에셋이 없을 때 대신 보이는 상자.
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Placeholder;
	// 머리 위 이름표. 화면 공간에 그려 항상 카메라를 향하고, 화면 글꼴을 쓰므로 한글이 나온다.
	UPROPERTY()
	TObjectPtr<UWidgetComponent> OverheadWidget;
};
