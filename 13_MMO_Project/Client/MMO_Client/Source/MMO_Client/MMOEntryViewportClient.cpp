#include "MMOEntryViewportClient.h"
#include "MMOEntryPlayerController.h"
#include "Engine/World.h"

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
