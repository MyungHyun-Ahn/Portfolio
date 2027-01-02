#include "MMOGamePlayerController.h"
#include "SkillBarSlots.h"
#include "GameClientSubsystem.h"
#include "MMOPlayerControlSettings.h"
#include "MMOSelfCharacter.h"
#include "NearbyMonster.h"
#include "Private/UI/SCombatPanel.h"
#include "Private/UI/SRevivePanel.h"
#include "Private/UI/SMapMoveDebug.h"
#include "Components/InputComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "InputCoreTypes.h"
#include "InputKeyEventArgs.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Application/SlateUser.h"
#include "Layout/WidgetPath.h"
#include "Widgets/SViewport.h"

namespace
{
	double HoldIntervalSeconds()
	{
		return FMath::Max(0.01f, GetDefault<UMMOPlayerControlSettings>()->HoldIntervalSeconds);
	}

	UGameClientSubsystem* FindGameSession(UGameInstance* Instance)
	{
		return Instance ? Instance->GetSubsystem<UGameClientSubsystem>() : nullptr;
	}
}

void AMMOGamePlayerController::DisableGameplayInput()
{
	blockGameplayInput(EPlayInput::Blocked);
}
void AMMOGamePlayerController::blockGameplayInput(EPlayInput state)
{
	if (auto* Session = FindGameSession(GetGameInstance()))
	{
		Session->CancelApproach(GetWorld());
	}
	PlayInput = state;
	SetHover(nullptr);
	ReleaseDestination();
	bDebugKeyDown = false;
	if (auto* Self = GetPawn<AMMOSelfCharacter>()) Self->SetGameplayDebug(false);
	bRestoreMode = false;
	if (!bEntryInputBlocked)
	{
		SetIgnoreMoveInput(true);
		SetIgnoreLookInput(true);
		bEntryInputBlocked = true;
	}
	RefreshInputModeAndHud();
}

void AMMOGamePlayerController::EnableGameplayInput()
{
	if (!GetPawn<AMMOSelfCharacter>()) return;
	if (bEntryInputBlocked)
	{
		SetIgnoreMoveInput(false);
		SetIgnoreLookInput(false);
		bEntryInputBlocked = false;
	}
	PlayInput = EPlayInput::Play;
	if (bViewportFocused)
	{
		RefreshInputModeAndHud();
	}
	else
	{
		syncRevivePanel();
	}
}

void AMMOGamePlayerController::ViewportFocusChanged(bool bFocused)
{
	if (bViewportFocused == bFocused) return;
	bViewportFocused = bFocused;
	if (!bFocused) SetHover(nullptr);
	bDebugKeyDown = false;
	if (PlayInput == EPlayInput::Blocked) return;
	ReleaseDestination();
	bRestoreMode = bFocused;
}

void AMMOGamePlayerController::RefreshInputModeAndHud()
{
	SyncMapMovePanel();
	SyncCombatPanel();
	syncRevivePanel();
	bShowMouseCursor = true;
	auto* Local = GetLocalPlayer();
	auto* EntryWorld = GetWorld();
	auto* Viewport = EntryWorld ? EntryWorld->GetGameViewport() : nullptr;
	if (!Local || !Viewport) return;
	const auto Widget = Viewport->GetGameViewportWidget();
	Local->GetSlateOperations() = FReply::Handled();
	if (PlayInput != EPlayInput::Play)
	{
		FInputModeUIOnly Mode;
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		SetInputMode(Mode);
	}
	else
	{
		FInputModeGameAndUI Mode;
		Mode.SetWidgetToFocus(Widget);
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		Mode.SetHideCursorDuringCapture(false);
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

void AMMOGamePlayerController::SyncMapMovePanel()
{
	auto* Local = GetLocalPlayer();
	auto* Viewport = GetWorld() ? GetWorld()->GetGameViewport() : nullptr;
	if (!Local || !Viewport || PlayInput != EPlayInput::Play || !GetPawn<AMMOSelfCharacter>())
	{
		if (Local && Viewport && MapMovePanel) Viewport->RemoveViewportWidgetForPlayer(Local, MapMovePanel.ToSharedRef());
		MapMovePanel.Reset();
		return;
	}
	if (MapMovePanel) return;
	MapMovePanel = SNew(SMapMoveDebug).OnRequested_Lambda([this](uint32 MapId)
	{
		ReleaseDestination();
		if (auto* Session = FindGameSession(GetGameInstance())) Session->RequestWorldMove(GetWorld(), MapId);
	});
	Viewport->AddViewportWidgetForPlayer(Local, MapMovePanel.ToSharedRef(), 10);
}

void AMMOGamePlayerController::EndPlay(const EEndPlayReason::Type Reason)
{
	PlayInput = EPlayInput::Blocked;
	SetHover(nullptr);
	SyncMapMovePanel();
	SyncCombatPanel();
	syncRevivePanel();
	Super::EndPlay(Reason);
}

bool AMMOGamePlayerController::InputKey(const FInputKeyEventArgs& Params)
{
	if (PlayInput == EPlayInput::Play && bViewportFocused)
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
	}
	return Super::InputKey(Params);
}

void AMMOGamePlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	InputComponent->BindKey(EKeys::LeftMouseButton, IE_Pressed, this, &AMMOGamePlayerController::PressDestination);
	InputComponent->BindKey(EKeys::LeftMouseButton, IE_Released, this, &AMMOGamePlayerController::ReleaseDestination);
	InputComponent->BindKey(FKey(FName(MMOSkillBar::Slash.Key)), IE_Pressed, this, &AMMOGamePlayerController::PressSlash);
	InputComponent->BindKey(FKey(FName(MMOSkillBar::Sweep.Key)), IE_Pressed, this, &AMMOGamePlayerController::PressSweep);
	InputComponent->BindKey(FKey(FName(MMOSkillBar::Pierce.Key)), IE_Pressed, this, &AMMOGamePlayerController::PressPierce);
	InputComponent->BindKey(FKey(FName(MMOSkillBar::Pillar.Key)), IE_Pressed, this, &AMMOGamePlayerController::PressPillar);
	InputComponent->BindKey(FKey(FName(MMOSkillBar::Fireball.Key)), IE_Pressed, this, &AMMOGamePlayerController::PressFireball);
	InputComponent->BindKey(FKey(FName(MMOSkillBar::Whirlwind.Key)), IE_Pressed, this, &AMMOGamePlayerController::PressWhirlwind);
	InputComponent->BindKey(EKeys::SpaceBar, IE_Pressed, this, &AMMOGamePlayerController::PressStop);
}

void AMMOGamePlayerController::PressDestination()
{
	if (PlayInput == EPlayInput::Blocked || !bViewportFocused || !GetPawn<AMMOSelfCharacter>() || IsMoveInputIgnored()) return;
	// 대상 표시는 누른 순간에만 바꾼다. 홀드 중에는 바닥 목적지만 다시 읽는다.
	if (auto* Monster = Hovered.Get(); Monster && Monster->GetHp() > 0)
	{
		Selected = Monster;
	}
	bHoldingDestination = true;
	NextSampleTime = GetWorld()->GetTimeSeconds() + HoldIntervalSeconds();
	SampleDestination(false);
}

void AMMOGamePlayerController::ReleaseDestination()
{
	bHoldingDestination = false;
}

void AMMOGamePlayerController::PressStop()
{
	ReleaseDestination();
	if (PlayInput == EPlayInput::Blocked || !bViewportFocused || !GetPawn<AMMOSelfCharacter>() || IsMoveInputIgnored()) return;
	if (auto* Session = FindGameSession(GetGameInstance())) Session->StopSelfMove(GetWorld());
}

void AMMOGamePlayerController::OnUnPossess()
{
	if (PlayInput != EPlayInput::Blocked) DisableGameplayInput();
	Super::OnUnPossess();
}

void AMMOGamePlayerController::updateRevivePanel()
{
	auto* pSelf = GetPawn<AMMOSelfCharacter>();
	if (PlayInput == EPlayInput::Blocked || !pSelf)
	{
		return;
	}
	auto* pSession = FindGameSession(GetGameInstance());
	uint32 townSeconds = 0;
	uint32 autoSeconds = 0;
	bool isPending = false;
	if (pSession && pSession->GetReviveState(GetWorld(), townSeconds, autoSeconds, isPending))
	{
		if (PlayInput != EPlayInput::Dead)
		{
			pSelf->SetDead(true);
			Selected.Reset();
			blockGameplayInput(EPlayInput::Dead);
		}
		if (m_spRevivePanel)
		{
			m_spRevivePanel->Update(townSeconds, autoSeconds, isPending);
		}
		return;
	}
	if (PlayInput == EPlayInput::Dead)
	{
		// 다른 맵으로 부활하면 기존 Pawn을 일으키거나 그 맵의 입력을 다시 열지 않는다.
		uint64 id = 0;
		int32 xCm = 0;
		int32 yCm = 0;
		if (pSession && pSession->GetSelfSpawn(GetWorld(), id, xCm, yCm))
		{
			pSelf->SetDead(false);
			EnableGameplayInput();
		}
		else
		{
			DisableGameplayInput();
		}
	}
}
void AMMOGamePlayerController::syncRevivePanel()
{
	auto* pLocal = GetLocalPlayer();
	auto* pViewport = GetWorld() ? GetWorld()->GetGameViewport() : nullptr;
	if (!pLocal || !pViewport || PlayInput != EPlayInput::Dead)
	{
		if (pLocal && pViewport && m_spRevivePanel)
		{
			pViewport->RemoveViewportWidgetForPlayer(pLocal, m_spRevivePanel.ToSharedRef());
		}
		m_spRevivePanel.Reset();
		return;
	}
	if (!m_spRevivePanel)
	{
		m_spRevivePanel = SNew(SRevivePanel).Tag(TEXT("RevivePanel"))
			.OnHere_UObject(this, &AMMOGamePlayerController::requestRevive, true)
			.OnTown_UObject(this, &AMMOGamePlayerController::requestRevive, false);
		pViewport->AddViewportWidgetForPlayer(pLocal, m_spRevivePanel.ToSharedRef(), 20);
	}
}
FReply AMMOGamePlayerController::requestRevive(bool useItem)
{
	auto* pSession = FindGameSession(GetGameInstance());
	if (PlayInput == EPlayInput::Dead && pSession && pSession->RequestRevive(GetWorld(), useItem))
	{
		updateRevivePanel();
	}
	return FReply::Handled();
}

void AMMOGamePlayerController::PlayerTick(float DeltaTime)
{
	updateRevivePanel();
	if (bRestoreMode)
	{
		bRestoreMode = false;
		RefreshInputModeAndHud();
	}
	UpdateHover();
	Super::PlayerTick(DeltaTime);
	if (m_combatPanel)
	{
		uint32 hp = 0;
		uint32 maxHp = 0;
		auto* pSession = FindGameSession(GetGameInstance());
		if (pSession && pSession->GetSelfHp(GetWorld(), hp, maxHp))
		{
			m_combatPanel->UpdateSelfHealth(hp, maxHp);
		}
		else
		{
			m_combatPanel->UpdateSelfHealth(0, 0);
		}
	}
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

void AMMOGamePlayerController::SampleDestination(bool bHeldSample)
{
	FHitResult Hit;
	if (TraceGround(Hit))
		if (auto* Session = FindGameSession(GetGameInstance()))
			Session->StartSelfMove(GetWorld(), Hit.ImpactPoint.X, Hit.ImpactPoint.Y, bHeldSample);
}

bool AMMOGamePlayerController::TraceGround(FHitResult& Hit) const
{
	static const TArray<TEnumAsByte<EObjectTypeQuery>> GroundObjects{UEngineTypes::ConvertToObjectType(ECC_WorldStatic)};
	return GetHitResultUnderCursorForObjects(GroundObjects, false, Hit);
}

void AMMOGamePlayerController::SetHover(ANearbyMonster* Monster)
{
	if (Hovered.Get() != Monster)
	{
		if (auto* Previous = Hovered.Get())
		{
			Previous->SetHovered(false);
		}
		if (Monster)
		{
			Monster->SetHovered(true);
		}
	}
	Hovered = Monster;
	CurrentMouseCursor = Monster ? EMouseCursor::Crosshairs : EMouseCursor::Default;
}

bool AMMOGamePlayerController::IsCursorOverViewport() const
{
	auto* View = GetWorld() ? GetWorld()->GetGameViewport() : nullptr;
	if (!View || !FSlateApplication::IsInitialized()) return false;
	auto& Slate = FSlateApplication::Get();
	const auto Path = Slate.LocateWindowUnderMouse(Slate.GetCursorPos(), Slate.GetInteractiveTopLevelWindows());
	return Path.IsValid() && Path.GetLastWidget() == View->GetGameViewportWidget();
}

void AMMOGamePlayerController::UpdateHover()
{
	if (PlayInput == EPlayInput::Play && bViewportFocused && GetPawn<AMMOSelfCharacter>() && IsCursorOverViewport())
	{
		FHitResult Hit;
		if (GetHitResultUnderCursorByChannel(UEngineTypes::ConvertToTraceType(ECC_GameTraceChannel1), false, Hit))
		{
			auto* Monster = Cast<ANearbyMonster>(Hit.GetActor());
			if (IsValid(Monster) && Monster->GetHp() > 0)
			{
				SetHover(Monster);
				return;
			}
		}
	}
	SetHover(nullptr);
}

void AMMOGamePlayerController::PressSlash()
{
	if (PlayInput == EPlayInput::Blocked || !bViewportFocused || IsMoveInputIgnored()) return;
	auto* Session = FindGameSession(GetGameInstance());
	auto* Target = Selected.Get();
	if (Session && Target && Target->GetHp() > 0)
	{
		if (Session->RequestSkillOrApproach(GetWorld(), MMOSkillBar::Slash.SkillId, Target->GetEntityId()))
		{
			ReleaseDestination();
		}
	}
}

void AMMOGamePlayerController::PressSweep()
{
	PressGroundSkill(MMOSkillBar::Sweep.SkillId);
}
void AMMOGamePlayerController::PressPierce()
{
	PressGroundSkill(MMOSkillBar::Pierce.SkillId);
}
void AMMOGamePlayerController::PressPillar()
{
	PressGroundSkill(MMOSkillBar::Pillar.SkillId);
}
void AMMOGamePlayerController::PressFireball()
{
	PressGroundSkill(MMOSkillBar::Fireball.SkillId);
}
void AMMOGamePlayerController::PressWhirlwind()
{
	if (PlayInput == EPlayInput::Blocked || !bViewportFocused || IsMoveInputIgnored())
	{
		return;
	}
	if (auto* Session = FindGameSession(GetGameInstance()))
	{
		// 시전자 중심 원의 좌표는 공용 세션의 현재 이동 위치로 정한다.
		// 다른 스킬처럼 보낸 뒤에는 좌클릭 홀드를 끝내 잠금이 풀려도 다시 걷지 않는다.
		if (Session->RequestSkill(GetWorld(), MMOSkillBar::Whirlwind.SkillId, 0, FVector2D::ZeroVector))
		{
			ReleaseDestination();
		}
	}
}
void AMMOGamePlayerController::PressGroundSkill(uint32 SkillId)
{
	if (PlayInput == EPlayInput::Blocked || !bViewportFocused || IsMoveInputIgnored())
	{
		return;
	}
	auto* Session = FindGameSession(GetGameInstance());
	FHitResult Ground;
	if (!Session) return;
	if ((SkillId == MMOSkillBar::Fireball.SkillId || SkillId == MMOSkillBar::Pillar.SkillId) && !IsCursorOverViewport()) return;
	Session->CancelApproach(GetWorld());
	if (TraceGround(Ground) && Session->RequestSkill(GetWorld(), SkillId, 0, FVector2D(Ground.ImpactPoint)))
	{
		ReleaseDestination();
	}
}

void AMMOGamePlayerController::SyncCombatPanel()
{
	auto* Local = GetLocalPlayer();
	auto* Viewport = GetWorld() ? GetWorld()->GetGameViewport() : nullptr;
	if (!Local || !Viewport || PlayInput == EPlayInput::Blocked)
	{
		Selected.Reset();
		if (Local && Viewport && m_combatPanel)
		{
			Viewport->RemoveViewportWidgetForPlayer(Local, m_combatPanel.ToSharedRef());
		}
		m_combatPanel.Reset();
		return;
	}
	if (m_combatPanel)
	{
		return;
	}
	auto* pSession = FindGameSession(GetGameInstance());
	m_combatPanel = SNew(SCombatPanel).Tag(TEXT("CombatPanel"))
		.SelfDamageRows(pSession ? pSession->GetSelfDamageRows(GetWorld()) : nullptr)
		.Target_Lambda([this]() { return Selected.Get(); })
		.CastProgress_Lambda([this]() -> TOptional<float>
		{
			auto* Session = FindGameSession(GetGameInstance());
			return Session ? Session->SelfCastProgress(GetWorld()) : TOptional<float>();
		})
		.Ready_Lambda([this](uint32 SkillId)
		{
			auto* Session = FindGameSession(GetGameInstance());
			return Session ? Session->SkillReadyFraction(GetWorld(), SkillId) : 1.f;
		});
	Viewport->AddViewportWidgetForPlayer(Local, m_combatPanel.ToSharedRef(), 1);
}
