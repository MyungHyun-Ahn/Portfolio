#pragma once

#include "GameFramework/Actor.h"
#include "NearbyCharacter.generated.h"

// 주변 표시는 Pawn이 아니며 컨트롤러와 입력을 소유하지 않는다.
UCLASS()
class ANearbyCharacter final : public AActor
{
	GENERATED_BODY()
public:
	ANearbyCharacter();
	ANearbyCharacter(FVTableHelper& helper);
	~ANearbyCharacter() override;

	void InitializeFromSpawn(const wchar_t* pNickname, uint32 hp, uint32 maxHp);
	bool IsNameplateVisible() const;
	void SetNameplateVisible(bool isVisible);
	void ApplyHpChange(uint32 hp, bool isSpawn = false);
	void ApplyHit(uint32 damage, uint32 hp);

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
	TObjectPtr<class UWidgetComponent> m_pOverhead;
	TUniquePtr<class CDamageNumbers> m_upDamageNumbers;
	TSharedPtr<class SVerticalBox> m_nameplate;
	TSharedPtr<class STextBlock> m_hpLabel;
	TSharedPtr<class SBox> m_hpFill;
	uint32 m_maxHp = 0;
};
