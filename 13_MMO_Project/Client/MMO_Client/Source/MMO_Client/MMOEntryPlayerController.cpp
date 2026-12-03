#include "MMOEntryPlayerController.h"
#include "GameLoginSubsystem.h"
#include "MMOMovementSettings.h"
#include "MMOSelfCharacter.h"
#include "Components/InputComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "InputCoreTypes.h"

namespace
{
	double HoldIntervalSeconds()
	{
		return FMath::Max(0.01f, GetDefault<UMMOMovementSettings>()->HoldIntervalSeconds);
	}

	UGameLoginSubsystem* FindLogin(UGameInstance* Instance)
	{
		return Instance ? Instance->GetSubsystem<UGameLoginSubsystem>() : nullptr;
	}
}

void AMMOEntryPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	InputComponent->BindKey(EKeys::LeftMouseButton, IE_Pressed, this, &AMMOEntryPlayerController::PressDestination);
	InputComponent->BindKey(EKeys::LeftMouseButton, IE_Released, this, &AMMOEntryPlayerController::ReleaseDestination);
	InputComponent->BindKey(EKeys::S, IE_Pressed, this, &AMMOEntryPlayerController::PressStop);
}

void AMMOEntryPlayerController::PressDestination()
{
	if (!GetPawn<AMMOSelfCharacter>() || IsMoveInputIgnored()) return;
	bHoldingDestination = true;
	NextSampleTime = GetWorld()->GetTimeSeconds() + HoldIntervalSeconds();
	SampleDestination(false);
}

void AMMOEntryPlayerController::ReleaseDestination()
{
	bHoldingDestination = false;
}

void AMMOEntryPlayerController::PressStop()
{
	ReleaseDestination();
	if (!GetPawn<AMMOSelfCharacter>() || IsMoveInputIgnored()) return;
	if (auto* Login = FindLogin(GetGameInstance())) Login->StopSelfMove(GetWorld());
}

void AMMOEntryPlayerController::OnUnPossess()
{
	ReleaseDestination();
	Super::OnUnPossess();
}

void AMMOEntryPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	if (!bHoldingDestination) return;
	if (!IsInputKeyDown(EKeys::LeftMouseButton) || !GetPawn<AMMOSelfCharacter>() || IsMoveInputIgnored())
	{
		ReleaseDestination();
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now >= NextSampleTime)
	{
		NextSampleTime = Now + HoldIntervalSeconds();
		SampleDestination(true);
	}
}

void AMMOEntryPlayerController::SampleDestination(bool bHeldSample)
{
	FHitResult Ground;
	static const TArray<TEnumAsByte<EObjectTypeQuery>> GroundObjects{UEngineTypes::ConvertToObjectType(ECC_WorldStatic)};
	if (GetHitResultUnderCursorForObjects(GroundObjects, false, Ground))
	{
		if (auto* Login = FindLogin(GetGameInstance()))
			Login->StartSelfMove(GetWorld(), Ground.ImpactPoint.X, Ground.ImpactPoint.Y, bHeldSample);
	}
}
