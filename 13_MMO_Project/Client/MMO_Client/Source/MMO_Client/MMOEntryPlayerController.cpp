#include "MMOEntryPlayerController.h"
#include "GameLoginSubsystem.h"
#include "MMOMovementSettings.h"
#include "MMOSelfCharacter.h"
#include "Private/UI/SMapMoveDebug.h"
#include "Components/InputComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "InputCoreTypes.h"
#include "InputKeyEventArgs.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Application/SlateUser.h"
#include "Layout/WidgetPath.h"
#include "Widgets/SViewport.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Styling/CoreStyle.h"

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

void AMMOEntryPlayerController::BlockEntryInput()
{
	PlayInput = EPlayInput::Blocked;
	ReleaseDestination();
	bDebugKeyDown = false;
	if (auto* Self = GetPawn<AMMOSelfCharacter>()) Self->SetGameplayDebug(false);
	ControlKeys = 0;
	bRestoreMode = false;
	if (!bEntryInputBlocked)
	{
		SetIgnoreMoveInput(true);
		SetIgnoreLookInput(true);
		bEntryInputBlocked = true;
	}
	ApplyPlayInput();
}

void AMMOEntryPlayerController::BeginPlayInput()
{
	if (!GetPawn<AMMOSelfCharacter>()) return;
	if (bEntryInputBlocked)
	{
		SetIgnoreMoveInput(false);
		SetIgnoreLookInput(false);
		bEntryInputBlocked = false;
	}
	PlayInput = EPlayInput::Look;
	if (bViewportFocused) ApplyPlayInput();
}

void AMMOEntryPlayerController::ViewportFocusChanged(bool bFocused)
{
	if (bViewportFocused == bFocused) return;
	bViewportFocused = bFocused;
	bDebugKeyDown = false;
	UpdateCenterGuide();
	if (PlayInput == EPlayInput::Blocked) return;
	ReleaseDestination();
	bRestoreMode = bFocused;
	ControlKeys = 0;
	if (bFocused && FSlateApplication::IsInitialized())
	{
		const auto Mods = FSlateApplication::Get().GetModifierKeys();
		ControlKeys = (Mods.IsLeftControlDown() ? 1 : 0) | (Mods.IsRightControlDown() ? 2 : 0);
	}
}

void AMMOEntryPlayerController::ApplyPlayInput()
{
	UpdateCenterGuide();
	UpdateMapMovePanel();
	bShowMouseCursor = PlayInput != EPlayInput::Look;
	auto* Local = GetLocalPlayer();
	auto* EntryWorld = GetWorld();
	auto* Viewport = EntryWorld ? EntryWorld->GetGameViewport() : nullptr;
	if (!Local || !Viewport) return;
	const auto Widget = Viewport->GetGameViewportWidget();
	Local->GetSlateOperations() = FReply::Handled();
	if (PlayInput == EPlayInput::Blocked)
	{
		FInputModeUIOnly Mode;
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		SetInputMode(Mode);
	}
	else if (PlayInput == EPlayInput::Cursor)
	{
		FInputModeGameAndUI Mode;
		Mode.SetWidgetToFocus(Widget);
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		Mode.SetHideCursorDuringCapture(false);
		SetInputMode(Mode);
	}
	else
	{
		CaptureFrame = GFrameCounter;
		FInputModeGameOnly Mode;
		Mode.SetConsumeCaptureMouseDown(false);
		SetInputMode(Mode);
	}

	// Possession and focus restoration happen outside a Slate input event.
	// Deliver this player's reply now instead of waiting for a mouse click.
	if (Widget && FSlateApplication::IsInitialized())
	{
		FWidgetPath Path;
		auto User = Local->GetSlateUser();
		auto& Slate = FSlateApplication::Get();
		if (User && Slate.GeneratePathToWidgetUnchecked(Widget.ToSharedRef(), Path))
		{
			const FReply Reply = Local->GetSlateOperations();
			Local->GetSlateOperations() = FReply::Unhandled();
			Slate.ProcessExternalReply(Path, Reply, User->GetUserIndex(), FSlateApplication::CursorPointerIndex);
		}
	}
}

void AMMOEntryPlayerController::UpdateCenterGuide()
{
	auto* Local = GetLocalPlayer();
	auto* Viewport = GetWorld() ? GetWorld()->GetGameViewport() : nullptr;
	if (!Local || !Viewport || !bViewportFocused || PlayInput != EPlayInput::Look || !GetPawn<AMMOSelfCharacter>())
	{
		if (Local && Viewport && CenterGuide) Viewport->RemoveViewportWidgetForPlayer(Local, CenterGuide.ToSharedRef());
		CenterGuide.Reset();
		return;
	}
	if (CenterGuide) return;
	const auto* White = FCoreStyle::Get().GetBrush("WhiteBrush");
	CenterGuide = SNew(SBox).Visibility(EVisibility::HitTestInvisible).HAlign(HAlign_Center).VAlign(VAlign_Center)
	[
		SNew(SBox).WidthOverride(6).HeightOverride(6).Tag(TEXT("MMOCenterGuide")).Visibility(EVisibility::HitTestInvisible)
		[
			SNew(SBorder).BorderImage(White).BorderBackgroundColor(FLinearColor::Black).Padding(1.5f)
			[SNew(SBorder).BorderImage(White).BorderBackgroundColor(FLinearColor::White)]
		]
	];
	Viewport->AddViewportWidgetForPlayer(Local, CenterGuide.ToSharedRef(), 0);
}

void AMMOEntryPlayerController::UpdateMapMovePanel()
{
	auto* Local = GetLocalPlayer();
	auto* Viewport = GetWorld() ? GetWorld()->GetGameViewport() : nullptr;
	if (!Local || !Viewport || PlayInput == EPlayInput::Blocked || !GetPawn<AMMOSelfCharacter>())
	{
		if (Local && Viewport && MapMovePanel) Viewport->RemoveViewportWidgetForPlayer(Local, MapMovePanel.ToSharedRef());
		MapMovePanel.Reset();
		return;
	}
	if (MapMovePanel) return;
	MapMovePanel = SNew(SMapMoveDebug).OnRequested_Lambda([this](uint32 MapId)
	{
		ReleaseDestination();
		if (auto* Login = FindLogin(GetGameInstance())) Login->RequestWorldMove(GetWorld(), MapId);
	});
	Viewport->AddViewportWidgetForPlayer(Local, MapMovePanel.ToSharedRef(), 10);
}

void AMMOEntryPlayerController::EndPlay(const EEndPlayReason::Type Reason)
{
	PlayInput = EPlayInput::Blocked;
	UpdateCenterGuide();
	UpdateMapMovePanel();
	Super::EndPlay(Reason);
}

bool AMMOEntryPlayerController::InputKey(const FInputKeyEventArgs& Params)
{
	if (PlayInput != EPlayInput::Blocked && bViewportFocused)
	{
		if (Params.Key == EKeys::F3)
		{
			if (Params.Event == IE_Released) bDebugKeyDown = false;
			if (Params.Event == IE_Pressed && !bDebugKeyDown)
			{
				bDebugKeyDown = true;
				if (auto* Self = GetPawn<AMMOSelfCharacter>()) Self->SetGameplayDebug(!Self->IsGameplayDebugEnabled());
			}
			return true;
		}
		const uint8 Bit = Params.Key == EKeys::LeftControl ? 1 : Params.Key == EKeys::RightControl ? 2 : 0;
		if (Bit)
		{
			if (Params.Event == IE_Released) ControlKeys &= ~Bit;
			if (Params.Event == IE_Pressed)
			{
				const bool bToggle = ControlKeys == 0;
				ControlKeys |= Bit;
				if (bToggle)
				{
					ReleaseDestination();
					PlayInput = PlayInput == EPlayInput::Look ? EPlayInput::Cursor : EPlayInput::Look;
					ApplyPlayInput();
				}
			}
			return true;
		}
		if (Params.Key == EKeys::MouseX || Params.Key == EKeys::MouseY)
		{
			if (PlayInput == EPlayInput::Look && !bRestoreMode && !IsLookInputIgnored() && GFrameCounter != CaptureFrame)
				if (auto* Self = GetPawn<AMMOSelfCharacter>())
					Self->ApplyLook(Params.Key == EKeys::MouseX ? Params.AmountDepressed : 0,
						Params.Key == EKeys::MouseY ? Params.AmountDepressed : 0);
			return true;
		}
	}
	return Super::InputKey(Params);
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
	if (PlayInput == EPlayInput::Blocked || !bViewportFocused || !GetPawn<AMMOSelfCharacter>() || IsMoveInputIgnored()) return;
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
	if (PlayInput != EPlayInput::Blocked) BlockEntryInput();
	Super::OnUnPossess();
}

void AMMOEntryPlayerController::PlayerTick(float DeltaTime)
{
	if (bRestoreMode)
	{
		bRestoreMode = false;
		ApplyPlayInput();
	}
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
	auto* Login = FindLogin(GetGameInstance());
	if (!Login) return;
	if (PlayInput == EPlayInput::Look)
	{
		auto* Self = GetPawn<AMMOSelfCharacter>();
		if (!Self) return;
		FVector Eye;
		FRotator View;
		GetPlayerViewPoint(Eye, View);
		FHitResult Floor;
		const FCollisionQueryParams Query(SCENE_QUERY_STAT(LookDestination), false, Self);
		if (GetWorld()->LineTraceSingleByObjectType(Floor, Eye, Eye + View.Vector() * HALF_WORLD_MAX,
			FCollisionObjectQueryParams(ECC_WorldStatic), Query) && Self->GetCharacterMovement()->IsWalkable(Floor))
			Login->StartSelfMove(GetWorld(), Floor.ImpactPoint.X, Floor.ImpactPoint.Y, bHeldSample);
		return;
	}
	FHitResult Ground;
	static const TArray<TEnumAsByte<EObjectTypeQuery>> GroundObjects{UEngineTypes::ConvertToObjectType(ECC_WorldStatic)};
	if (GetHitResultUnderCursorForObjects(GroundObjects, false, Ground))
		Login->StartSelfMove(GetWorld(), Ground.ImpactPoint.X, Ground.ImpactPoint.Y, bHeldSample);
}
