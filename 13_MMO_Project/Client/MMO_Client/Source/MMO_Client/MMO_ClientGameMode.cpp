// Copyright Epic Games, Inc. All Rights Reserved.

#include "MMO_ClientGameMode.h"
#include "MMOSelfCharacter.h"

#include "MMOEntryPlayerController.h"
#include "GameClientSubsystem.h"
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



void AMMOEntryGameMode::PostLogin(APlayerController* NewPlayer)
{
	Super::PostLogin(NewPlayer);
	if (auto* PC = Cast<AMMOEntryPlayerController>(NewPlayer); PC && PC->IsLocalController()) PC->BlockEntryInput();
}

void AMMOEntryGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UWorld* World = GetWorld();
	UGameInstance* Instance = GetGameInstance();
	if (!Instance || World != Instance->GetWorld() || World->bIsTearingDown) return;
	auto* PC = Cast<AMMOEntryPlayerController>(Instance->GetFirstLocalPlayerController(World));
	auto* Login = Instance->GetSubsystem<UGameClientSubsystem>();
	uint64 Id = 0;
	int32 X = 0, Y = 0;
	if (!Login || !Login->GetSelfSpawn(World, Id, X, Y))
	{
		if (auto* Pawn = Self.Get())
		{
			if (PC && PC->GetPawn() == Pawn)
				PC->UnPossess();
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
			Pawn->UpdateLocomotion(VX, VY);
			Pawn->SetActorLocation(FVector(PredictedX, PredictedY, Pawn->GetActorLocation().Z), false, nullptr, ETeleportType::TeleportPhysics);
		}
		if (Pawn->IsGameplayDebugEnabled())
		{
			FVector2D Destination;
			TOptional<FVector2D> PathEnd;
			if (PC && PC->GetPawn() == Pawn && Login->GetSelfDestination(World, Destination))
			{
				PathEnd = Destination;
			}
			Pawn->UpdateGameplayDebug(PathEnd);
		}
		return;
	}
	if (bSpawnAttempted || !PC || PC->GetPawn()) return;
	bSpawnAttempted = true;

	FHitResult Floor;
	if (!World->LineTraceSingleByChannel(Floor, FVector(X, Y, 10000), FVector(X, Y, -10000), ECC_WorldStatic) ||
		!GetDefault<AMMOSelfCharacter>()->GetMesh()->GetSkeletalMeshAsset())
	{
		// 레벨 스트리밍이 늦으면 첫 Tick에 바닥이 없을 수 있다. 다음 Tick에 다시 시도하고 경고는 한 번만 남긴다.
		bSpawnAttempted = false;
		if (!bSpawnUnavailableReported)
		{
			bSpawnUnavailableReported = true;
			UE_LOG(LogTemp, Warning, TEXT("event=self_spawn_unavailable x=%d y=%d | 바닥이나 캐릭터 메시가 없어 다음 프레임에 다시 시도합니다."), X, Y);
		}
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
	PC->BeginPlayInput();
	UE_LOG(LogTemp, Log, TEXT("event=self_spawned id=%llu x=%d y=%d"), Id, X, Y);
}