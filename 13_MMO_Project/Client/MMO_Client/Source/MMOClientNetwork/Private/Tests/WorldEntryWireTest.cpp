#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING
#include "GameClientSubsystem.h"
#include "NearbyCharacter.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "EngineUtils.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{
	void SamplePose(AActor& Actor, const TCHAR* Role)
	{
		auto* Mesh = Actor.FindComponentByClass<USkeletalMeshComponent>();
		if (!Mesh) return;
		// NullRHI has no visible meshes. Allow normal world ticks to evaluate bones; never advance playback here.
		Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		auto* Node = Mesh->GetSingleNodeInstance();
		FVector Input(0), Filtered(0);
		if (Node) Node->GetBlendSpaceState(Input, Filtered);
		const auto Foot = Mesh->GetSocketTransform(TEXT("foot_l"), RTS_Component).GetLocation();
		const auto P = Actor.GetActorLocation();
		UE_LOG(LogTemp, Display, TEXT("event=pose role=%s id=%u xy=%.2f:%.2f asset=%s speed=%.2f time=%.5f foot=%.4f"),
			Role, Actor.GetUniqueID(), P.X, P.Y, *GetNameSafe(Node ? Node->GetCurrentAsset() : nullptr), Input.Y,
			Node ? Node->GetCurrentTime() : 0.f, Foot.X);
	}
	// 테스트 러너가 소유한 loopback peer로만 실행한다. 승인이나 완료는 주입하지 않는다.
	FAutoConsoleCommandWithWorld StartWireTest(TEXT("MMO.Test.WorldEntry"), TEXT("Exercise world entry with a test-owned peer"),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			int32 Port = 0;
			if (!World || !World->IsGameWorld() || !FParse::Value(FCommandLine::Get(), TEXT("-MMOGamePort="), Port) || Port <= 0) return;
			auto* Instance = World->GetGameInstance();
			if (!Instance || !Instance->GetSubsystem<UGameClientSubsystem>()->StartLogin(TEXT("407"), 0)) return;
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(Instance, [Instance, Frames = 0, Previous = FString(), Retried = false](float) mutable
			{
				auto* Current = Instance->GetWorld();
				if (!Current) return true;
				auto* Context = GEngine->GetWorldContextFromWorld(Current);
				if (Context && Context->TravelURL.Contains(TEXT("MMOEntry=")))
				{
					if (FParse::Param(FCommandLine::Get(), TEXT("TestWrongTicket")))
						Context->TravelURL = TEXT("/Game/Maps/Lvl_FlatTest?MMOEntry=obsolete?game=/Script/MMO_Client.MMOWorldGameMode");
					if (FParse::Param(FCommandLine::Get(), TEXT("TestMissingLevel"))) Context->TravelURL = TEXT("/Game/Maps/NonexistentStep2Test");
				}
				if (FParse::Param(FCommandLine::Get(), TEXT("PoseWire")) && Current->URL.HasOption(TEXT("MMOEntry=")))
				{
					auto* PC = Current->GetFirstPlayerController();
					if (PC && PC->GetPawn()) SamplePose(*PC->GetPawn(), TEXT("Self"));
					for (TActorIterator<ANearbyCharacter> It(Current); It; ++It)
						SamplePose(**It, *It->FindComponentByClass<UTextRenderComponent>()->Text.ToString());
				}
				if (FParse::Param(FCommandLine::Get(), TEXT("NearbyWire")) && Current->HasBegunPlay() && Current->URL.HasOption(TEXT("MMOEntry=")))
				{
					auto* Owner = Instance->GetSubsystem<UGameClientSubsystem>();
					auto* PC = Current->GetFirstPlayerController();
					if (!PC) return true;
					TArray<FString> Rows;
					for (TActorIterator<ANearbyCharacter> It(Current); It; ++It)
					{
						const FVector P = It->GetActorLocation();
						auto* Label = It->FindComponentByClass<UTextRenderComponent>();
						Rows.Add(FString::Printf(TEXT("%u:%.9g:%.9g:%s"), It->GetUniqueID(), P.X, P.Y, Label ? *Label->Text.ToString() : TEXT("!missing")));
					}
					Rows.Sort();
					int32 Pawns = 0;
					for (TActorIterator<APawn> It(Current); It; ++It) ++Pawns;
					APawn* Pawn = PC->GetPawn();
					const FVector P = Pawn ? Pawn->GetActorLocation() : FVector::ZeroVector;
					const bool Failed = Owner->GetSessionPhase() == EGameSessionPhase::Failed;
					FString State = FString::Printf(TEXT("owner=%u world=%s failed=%d pawns=%d self=%u xy=%.9g:%.9g rows=[%s]"),
						Owner->GetUniqueID(), Current->URL.GetOption(TEXT("MMOEntry="), TEXT("")), Failed, Pawns, Pawn ? Pawn->GetUniqueID() : 0u, P.X, P.Y, *FString::Join(Rows, TEXT(",")));
					if (Previous != State)
					{
						UE_LOG(LogTemp, Display, TEXT("event=nearby_wire %s"), *State);
						Previous = MoveTemp(State);
					}
					if (!Retried && Failed && Rows.IsEmpty() && !Pawns && FParse::Param(FCommandLine::Get(), TEXT("NearbyRetry")))
					{
						Retried = true;
						Owner->StartLogin(TEXT("408"), 0);
					}
				}
				if (Current->HasBegunPlay() && Current->GetPackage()->GetName() == TEXT("/Game/Maps/Lvl_FlatTest") && (++Frames == 1 || Frames % 100 == 0))
				{
					auto* PC = Current->GetFirstPlayerController();
					APawn* Pawn = PC ? PC->GetPawn() : nullptr;
					const FVector Position = Pawn ? Pawn->GetActorLocation() : FVector::ZeroVector;
					UE_LOG(LogTemp, Display, TEXT("event=entry_test_observation ticks=%d accepted=%d controller=%d pawn=%d moveBlocked=%d lookBlocked=%d object=%u x=%.2f y=%.2f"),
						Frames, Instance->GetSubsystem<UGameClientSubsystem>()->GetSessionPhase() == EGameSessionPhase::Accepted,
						PC != nullptr, Pawn != nullptr,
						PC && PC->IsMoveInputIgnored(), PC && PC->IsLookInputIgnored(), Pawn ? Pawn->GetUniqueID() : 0u, Position.X, Position.Y);
				}
				return true;
			}));
		}));
}
#endif
