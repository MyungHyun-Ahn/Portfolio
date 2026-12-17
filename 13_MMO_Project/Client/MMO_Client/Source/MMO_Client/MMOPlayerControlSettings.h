#pragma once

#include "Engine/DeveloperSettings.h"
#include "MMOPlayerControlSettings.generated.h"

UCLASS(Config=Game, DefaultConfig, meta=(DisplayName="MMO Movement"))
class UMMOPlayerControlSettings final : public UDeveloperSettings
{
	GENERATED_BODY()
public:
	UPROPERTY(Config, EditAnywhere, Category="Input", meta=(ClampMin="0.01", Units="s"))
	float HoldIntervalSeconds = 0.2f;
	UPROPERTY(Config, EditAnywhere, Category="Input", meta=(ClampMin="0", Units="cm"))
	float ApproachMarginCm;
	UPROPERTY(Config, EditAnywhere, Category="Camera", meta=(Units="deg"))
	float CameraPitch;
	UPROPERTY(Config, EditAnywhere, Category="Camera", meta=(Units="deg"))
	float CameraYaw;
	UPROPERTY(Config, EditAnywhere, Category="Camera", meta=(ClampMin="1", Units="cm"))
	float CameraDistanceCm;
};
