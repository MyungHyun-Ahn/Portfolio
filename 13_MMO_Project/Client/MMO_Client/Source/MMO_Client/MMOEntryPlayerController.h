#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "MMOEntryPlayerController.generated.h"

UCLASS()
class AMMOEntryPlayerController final : public APlayerController
{
	GENERATED_BODY()
public:
	void BlockEntryInput();
	void BeginPlayInput();
	void ViewportFocusChanged(bool bFocused);
	virtual bool InputKey(const FInputKeyEventArgs& Params) override;
protected:
	virtual void SetupInputComponent() override;
	virtual void PlayerTick(float DeltaTime) override;
	virtual void OnUnPossess() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
	enum class EPlayInput : uint8 { Blocked, Look, Cursor };
	EPlayInput PlayInput = EPlayInput::Blocked;
	bool bEntryInputBlocked = false;
	bool bViewportFocused = true;
	bool bDebugKeyDown = false;
	bool bRestoreMode = false;
	uint8 ControlKeys = 0;
	uint64 CaptureFrame = 0;
	void ApplyPlayInput();
	void UpdateCenterGuide();
	TSharedPtr<SWidget> CenterGuide;
	void PressDestination();
	void ReleaseDestination();
	void PressStop();
	void SampleDestination(bool bHeldSample);
	bool bHoldingDestination = false;
	double NextSampleTime = 0.0;
};
