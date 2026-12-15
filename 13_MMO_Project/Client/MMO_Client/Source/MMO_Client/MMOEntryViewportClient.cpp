#include "MMOEntryViewportClient.h"
#include "MMOEntryPlayerController.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "GameClientSubsystem.h"
#include "MMOSelfCharacter.h"
#include "Camera/PlayerCameraManager.h"

void UMMOEntryViewportClient::Draw(FViewport* InViewport, FCanvas* SceneCanvas)
{
	auto* EntryWorld = GetWorld();
	auto* PC = EntryWorld ? EntryWorld->GetFirstPlayerController<AMMOEntryPlayerController>() : nullptr;
	auto* Self = PC ? Cast<AMMOSelfCharacter>(PC->GetPawn()) : nullptr;
	const bool bSelfView = Self && PC->GetViewTarget() == Self && !bDisableWorldRendering;
	if (bSelfView && LastEntryCamera.Get() != Self && PC->PlayerCameraManager)
	{
		// 입장 직전 카메라의 노출에서 보간하지 않고 새 시점의 측광값으로 시작한다.
		PC->PlayerCameraManager->SetGameCameraCutThisFrame();
		LastEntryCamera = Self;
	}
	Super::Draw(InViewport, SceneCanvas);
	if (bSelfView)
	{
		EntryWorld->GetGameInstance()->GetSubsystem<UGameClientSubsystem>()->OnSelfCameraView(EntryWorld, Self->GetNetEntityId());
	}
}

void UMMOEntryViewportClient::LostFocus(FViewport* InViewport)
{
	if (UWorld* EntryWorld = GetWorld())
		if (auto* PC = EntryWorld->GetFirstPlayerController<AMMOEntryPlayerController>()) PC->ViewportFocusChanged(false);
	Super::LostFocus(InViewport);
}

void UMMOEntryViewportClient::ReceivedFocus(FViewport* InViewport)
{
	Super::ReceivedFocus(InViewport);
	if (UWorld* EntryWorld = GetWorld())
		if (auto* PC = EntryWorld->GetFirstPlayerController<AMMOEntryPlayerController>()) PC->ViewportFocusChanged(true);
}
