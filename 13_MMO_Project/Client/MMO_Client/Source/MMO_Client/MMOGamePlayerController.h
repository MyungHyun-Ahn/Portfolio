#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "MMOGamePlayerController.generated.h"

UCLASS()
class AMMOGamePlayerController final : public APlayerController
{
	GENERATED_BODY()
public:
	void DisableGameplayInput();
	void EnableGameplayInput();
	void ViewportFocusChanged(bool bFocused);
	virtual bool InputKey(const FInputKeyEventArgs& Params) override;
protected:
	virtual void SetupInputComponent() override;
	virtual void PlayerTick(float DeltaTime) override;
	virtual void OnUnPossess() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
	enum class EPlayInput : uint8 { Blocked, Play, Dead };
	void blockGameplayInput(EPlayInput state);

	void updateRevivePanel();
	void syncRevivePanel();
	FReply requestRevive(bool useItem);

private:
	TSharedPtr<class SRevivePanel> m_spRevivePanel;
	EPlayInput PlayInput = EPlayInput::Blocked;
	bool bEntryInputBlocked = false;
	bool bViewportFocused = true;
	bool bDebugKeyDown = false;
	bool bRestoreMode = false;
	void RefreshInputModeAndHud();
	// 개발용 맵 이동 패널. 플레이 입력이 열려 있는 동안 화면 오른쪽 아래에 둔다.
	void SyncMapMovePanel();
	TSharedPtr<SWidget> MapMovePanel;
	void PressDestination();
	void ReleaseDestination();
	void PressStop();
	void PressSlash();
	void PressSweep();
	void PressPierce();
	void PressWhirlwind();
	void PressPillar();
	void PressFireball();
	void PressGroundSkill(uint32 SkillId);
	bool TraceGround(FHitResult& Hit) const;
	void SyncCombatPanel();
	TSharedPtr<class SCombatPanel> m_combatPanel;
	bool IsCursorOverViewport() const;
	void UpdateHover();
	void SetHover(class ANearbyMonster* Monster);
	TWeakObjectPtr<ANearbyMonster> Hovered;
	TWeakObjectPtr<ANearbyMonster> Selected;
	void SampleDestination(bool bHeldSample);
	bool bHoldingDestination = false;
	double NextSampleTime = 0.0;
};
