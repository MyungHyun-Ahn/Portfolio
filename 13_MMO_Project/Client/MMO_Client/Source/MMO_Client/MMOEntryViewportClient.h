#pragma once

#include "Engine/GameViewportClient.h"
#include "MMOEntryViewportClient.generated.h"

UCLASS()
class UMMOEntryViewportClient final : public UGameViewportClient
{
	GENERATED_BODY()
public:
	virtual void LostFocus(FViewport* InViewport) override;
	virtual void ReceivedFocus(FViewport* InViewport) override;
};
