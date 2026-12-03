// Copyright Epic Games, Inc. All Rights Reserved.

#include "MMO_ClientGameMode.h"
#include "MMOSelfCharacter.h"
#include "CharacterLocomotion.h"
#include "MMOEntryPlayerController.h"
#include "GameLoginSubsystem.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

AMMO_ClientGameMode::AMMO_ClientGameMode()
{
	// stub
}

AMMOEntryGameMode::AMMOEntryGameMode()
{
	PlayerControllerClass = AMMOEntryPlayerController::StaticClass();
	DefaultPawnClass = nullptr;
	SpectatorClass = nullptr;
	bStartPlayersAsSpectators = true;
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
}

namespace
{
	void SetEntryInput(APlayerController& Controller, bool bPlaying)
	{
		Controller.SetIgnoreMoveInput(!bPlaying);
		Controller.SetIgnoreLookInput(!bPlaying);
		// 마우스로 목적지를 지정하는 게임이므로 플레이 중에도 커서를 보이고 뷰포트에 가두지 않는다.
		Controller.bShowMouseCursor = true;
		if (bPlaying)
		{
			FInputModeGameAndUI Mode;
			Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
			Mode.SetHideCursorDuringCapture(false);
			Controller.SetInputMode(Mode);
		}
		else Controller.SetInputMode(FInputModeUIOnly());
	}
}

void AMMOEntryGameMode::PostLogin(APlayerController* NewPlayer)
{
	Super::PostLogin(NewPlayer);
	if (NewPlayer->IsLocalController()) SetEntryInput(*NewPlayer, false);
}

void AMMOEntryGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UWorld* World = GetWorld();
	UGameInstance* Instance = GetGameInstance();
	if (!Instance || World != Instance->GetWorld() || World->bIsTearingDown) return;
	auto* PC = Instance->GetFirstLocalPlayerController(World);
	auto* Login = Instance->GetSubsystem<UGameLoginSubsystem>();
	uint64 Id = 0;
	int32 X = 0, Y = 0;
	if (!Login || !Login->GetSelfSpawn(World, Id, X, Y))
	{
		if (auto* Pawn = Self.Get())
		{
			if (PC && PC->GetPawn() == Pawn)
			{
				PC->UnPossess();
				SetEntryInput(*PC, false);
			}
			UE_LOG(LogTemp, Log, TEXT("event=self_despawned id=%llu"), Pawn->GetNetEntityId());
			Pawn->Destroy();
			Self.Reset();
		}
		return;
	}
	if (auto* Pawn = Self.Get())
	{
		double PredictedX, PredictedY, VX, VY;
		if (PC && PC->GetPawn() == Pawn && Login->GetSelfMotion(World, PredictedX, PredictedY, VX, VY))
		{
			CharacterLocomotion::Update(*Pawn->GetMesh(), VX, VY);
			Pawn->SetActorLocation(FVector(PredictedX, PredictedY, Pawn->GetActorLocation().Z), false, nullptr, ETeleportType::TeleportPhysics);
		}
		return;
	}
	if (bSpawnAttempted || !PC || PC->GetPawn()) return;
	bSpawnAttempted = true;

	FHitResult Floor;
	if (!World->LineTraceSingleByChannel(Floor, FVector(X, Y, 10000), FVector(X, Y, -10000), ECC_WorldStatic) ||
		!GetDefault<AMMOSelfCharacter>()->GetMesh()->GetSkeletalMeshAsset())
	{
		UE_LOG(LogTemp, Warning, TEXT("event=self_spawn_unavailable x=%d y=%d"), X, Y);
		return;
	}
	const double HalfHeight = GetDefault<AMMOSelfCharacter>()->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const FTransform Transform(FVector(X, Y, Floor.ImpactPoint.Z + HalfHeight));
	auto* Pawn = World->SpawnActorDeferred<AMMOSelfCharacter>(AMMOSelfCharacter::StaticClass(), Transform,
		nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Pawn) return;
	Pawn->NetEntityId = Id;
	Pawn->FinishSpawning(Transform);
	PC->Possess(Pawn);
	if (PC->GetPawn() != Pawn)
	{
		Pawn->Destroy();
		return;
	}
	Self = Pawn;
	SetEntryInput(*PC, true);
	UE_LOG(LogTemp, Log, TEXT("event=self_spawned id=%llu x=%d y=%d"), Id, X, Y);
}