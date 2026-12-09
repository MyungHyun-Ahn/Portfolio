#include "MMOEntryPlayerController.h"
#include "SkillBarRecipe.h"
#include "GameLoginSubsystem.h"
#include "MMOMovementSettings.h"
#include "MMOSelfCharacter.h"
#include "NearbyMonster.h"
#include "Private/UI/SCombatPanel.h"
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
	UpdateCombatPanel();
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
	UpdateCombatPanel();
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
	InputComponent->BindKey(FKey(FName(MMOSkillBar::Slash.Key)), IE_Pressed, this, &AMMOEntryPlayerController::PressSlash);
	InputComponent->BindKey(FKey(FName(MMOSkillBar::Sweep.Key)), IE_Pressed, this, &AMMOEntryPlayerController::PressSweep);
	InputComponent->BindKey(FKey(FName(MMOSkillBar::Pierce.Key)), IE_Pressed, this, &AMMOEntryPlayerController::PressPierce);
	InputComponent->BindKey(FKey(FName(MMOSkillBar::Whirlwind.Key)), IE_Pressed, this, &AMMOEntryPlayerController::PressWhirlwind);
	InputComponent->BindKey(EKeys::RightMouseButton, IE_Pressed, this, &AMMOEntryPlayerController::SelectMonster);
	InputComponent->BindKey(EKeys::SpaceBar, IE_Pressed, this, &AMMOEntryPlayerController::PressStop);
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
	if (PlayInput == EPlayInput::Blocked || !bViewportFocused || !GetPawn<AMMOSelfCharacter>() || IsMoveInputIgnored()) return;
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
	if (Selected.IsValid() && Selected->GetHp() == 0) Selected.Reset();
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
	FHitResult Hit;
	if (TraceGround(Hit))
		if (auto* Login = FindLogin(GetGameInstance()))
			Login->StartSelfMove(GetWorld(), Hit.ImpactPoint.X, Hit.ImpactPoint.Y, bHeldSample);
}

bool AMMOEntryPlayerController::TraceGround(FHitResult& Hit) const
{
	if (PlayInput == EPlayInput::Look)
	{
		auto* Self = GetPawn<AMMOSelfCharacter>();
		if (!Self) return false;
		FVector Eye;
		FRotator View;
		GetPlayerViewPoint(Eye, View);
		return GetWorld()->LineTraceSingleByObjectType(Hit, Eye, Eye + View.Vector() * HALF_WORLD_MAX,
			FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams(NAME_None, false, Self))
			&& Self->GetCharacterMovement()->IsWalkable(Hit);
	}
	static const TArray<TEnumAsByte<EObjectTypeQuery>> GroundObjects{UEngineTypes::ConvertToObjectType(ECC_WorldStatic)};
	return GetHitResultUnderCursorForObjects(GroundObjects, false, Hit);
}

void AMMOEntryPlayerController::SelectMonster()
{
	if (PlayInput == EPlayInput::Blocked || !bViewportFocused || IsMoveInputIgnored()) return;
	FHitResult Hit;
	if (PlayInput == EPlayInput::Look)
	{
		FVector Eye;
		FRotator View;
		GetPlayerViewPoint(Eye, View);
		GetWorld()->LineTraceSingleByChannel(Hit, Eye, Eye + View.Vector() * HALF_WORLD_MAX, ECC_GameTraceChannel1);
	}
	else GetHitResultUnderCursorByChannel(UEngineTypes::ConvertToTraceType(ECC_GameTraceChannel1), false, Hit);
	Selected = Cast<ANearbyMonster>(Hit.GetActor());
}

void AMMOEntryPlayerController::PressSlash()
{
	if (PlayInput == EPlayInput::Blocked || !bViewportFocused || IsMoveInputIgnored()) return;
	auto* Login = FindLogin(GetGameInstance());
	if (!Login) return;
	if (!Selected.IsValid() || Selected->GetHp() == 0)
	{
		FHitResult Ground;
		Selected = TraceGround(Ground) ? Login->FindSlashTarget(GetWorld(), FVector2D(Ground.ImpactPoint)) : nullptr;
	}
	if (Selected.IsValid() && Login->RequestSkill(GetWorld(), MMOSkillBar::Slash.SkillId, Selected->GetEntityId(), FVector2D::ZeroVector)) ReleaseDestination();
}

void AMMOEntryPlayerController::PressSweep()
{
	PressGroundSkill(MMOSkillBar::Sweep.SkillId);
}
void AMMOEntryPlayerController::PressPierce()
{
	PressGroundSkill(MMOSkillBar::Pierce.SkillId);
}
void AMMOEntryPlayerController::PressWhirlwind()
{
	if (PlayInput == EPlayInput::Blocked || !bViewportFocused || IsMoveInputIgnored())
	{
		return;
	}
	if (auto* Login = FindLogin(GetGameInstance()))
	{
		// 시전자 중심 원의 좌표는 공용 세션의 현재 이동 위치로 정한다.
		Login->RequestSkill(GetWorld(), MMOSkillBar::Whirlwind.SkillId, 0, FVector2D::ZeroVector);
	}
}
void AMMOEntryPlayerController::PressGroundSkill(uint32 SkillId)
{
	if (PlayInput == EPlayInput::Blocked || !bViewportFocused || IsMoveInputIgnored())
	{
		return;
	}
	auto* Login = FindLogin(GetGameInstance());
	FHitResult Ground;
	if (Login && TraceGround(Ground) && Login->RequestSkill(GetWorld(), SkillId, 0, FVector2D(Ground.ImpactPoint)))
	{
		ReleaseDestination();
	}
}

void AMMOEntryPlayerController::UpdateCombatPanel()
{
	auto* Local = GetLocalPlayer();
	auto* Viewport = GetWorld() ? GetWorld()->GetGameViewport() : nullptr;
	if (!Local || !Viewport || PlayInput == EPlayInput::Blocked)
	{
		Selected.Reset();
		if (Local && Viewport && CombatPanel) Viewport->RemoveViewportWidgetForPlayer(Local, CombatPanel.ToSharedRef());
		CombatPanel.Reset();
		return;
	}
	if (CombatPanel) return;
	CombatPanel = SNew(SCombatPanel).Tag(TEXT("CombatPanel"))
		.Target_Lambda([this]() { return Selected.Get(); })
		.CastProgress_Lambda([this]() -> TOptional<float>
		{
			auto* Login = FindLogin(GetGameInstance());
			return Login ? Login->SelfCastProgress(GetWorld()) : TOptional<float>();
		})
		.Ready_Lambda([this](uint32 SkillId)
		{
			auto* Login = FindLogin(GetGameInstance());
			return Login ? Login->SkillReadyFraction(GetWorld(), SkillId) : 1.f;
		});
	Viewport->AddViewportWidgetForPlayer(Local, CombatPanel.ToSharedRef(), 1);
}
