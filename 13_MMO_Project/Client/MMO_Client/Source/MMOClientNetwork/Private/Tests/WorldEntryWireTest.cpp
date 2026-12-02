#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING
#include "GameLoginSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{
	// 테스트 러너가 소유한 loopback peer로만 실행한다. 승인이나 완료는 주입하지 않는다.
	FAutoConsoleCommandWithWorld StartWireTest(TEXT("MMO.Test.WorldEntry"), TEXT("Exercise world entry with a test-owned peer"),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			int32 Port = 0;
			if (!World || !World->IsGameWorld() || !FParse::Value(FCommandLine::Get(), TEXT("-MMOGamePort="), Port) || Port <= 0) return;
			auto* Instance = World->GetGameInstance();
			if (!Instance || !Instance->GetSubsystem<UGameLoginSubsystem>()->SubmitLoginId(TEXT("407"))) return;
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(Instance, [Instance, Frames = 0](float) mutable
			{
				auto* Current = Instance->GetWorld();
				if (!Current) return true;
				auto* Context = GEngine->GetWorldContextFromWorld(Current);
				if (Context && Context->TravelURL.Contains(TEXT("MMOEntry=")))
				{
					if (FParse::Param(FCommandLine::Get(), TEXT("TestWrongTicket"))) Context->TravelURL = TEXT("/Game/Maps/Lvl_FlatTest?MMOEntry=obsolete?game=/Script/MMO_Client.MMOEntryGameMode");
					if (FParse::Param(FCommandLine::Get(), TEXT("TestMissingLevel"))) Context->TravelURL = TEXT("/Game/Maps/NonexistentStep2Test");
				}
				if (Current->HasBegunPlay() && Current->GetPackage()->GetName() == TEXT("/Game/Maps/Lvl_FlatTest") && (++Frames == 1 || Frames % 100 == 0))
				{
					auto* PC = Current->GetFirstPlayerController();
					APawn* Pawn = PC ? PC->GetPawn() : nullptr;
					const FVector Position = Pawn ? Pawn->GetActorLocation() : FVector::ZeroVector;
					UE_LOG(LogTemp, Display, TEXT("event=entry_test_observation ticks=%d accepted=%d controller=%d pawn=%d moveBlocked=%d lookBlocked=%d object=%u x=%.2f y=%.2f"),
						Frames, Instance->GetSubsystem<UGameLoginSubsystem>()->GetLoginPhase() == EGameLoginPhase::Accepted, PC != nullptr, Pawn != nullptr,
						PC && PC->IsMoveInputIgnored(), PC && PC->IsLookInputIgnored(), Pawn ? Pawn->GetUniqueID() : 0u, Position.X, Position.Y);
				}
				return true;
			}));
		}));
}
#endif
