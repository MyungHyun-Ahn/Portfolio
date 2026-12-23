#include "CoreMinimal.h"
#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING
#include "MMOGamePlayerController.h"
#include "MMOSelfCharacter.h"
#include "GameClientSubsystem.h"
#include "Components/CapsuleComponent.h"
#include "Components/LineBatchComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "InputKeyEventArgs.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{
FAutoConsoleCommandWithWorld DebugWire(TEXT("MMO.Test.GameplayDebug"), TEXT("Observe local debug geometry during movement"),
 FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* Initial)
 {
    // Development 게임에도 들어가므로 시험 실행(-GameplayDebugWire)이 아니면 아무것도 하지 않는다.
    auto* GI = Initial && Initial->IsGameWorld() && FParse::Param(FCommandLine::Get(), TEXT("GameplayDebugWire")) ? Initial->GetGameInstance() : nullptr;
    if (!GI) return;
    FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(GI, [GI, Stage = 0](float) mutable
    {
        auto* World = GI->GetWorld();
        auto* PC = World ? Cast<AMMOGamePlayerController>(GI->GetFirstLocalPlayerController(World)) : nullptr;
        auto* Pawn = PC ? PC->GetPawn<AMMOSelfCharacter>() : nullptr;
        if (!Pawn) return true;
        auto* Login = GI->GetSubsystem<UGameClientSubsystem>();
        auto Key = [&](FKey K, EInputEvent E) {
            PC->InputKey(FInputKeyEventArgs(GI->GetGameViewportClient()->Viewport, INPUTDEVICEID_NONE, K, E, FPlatformTime::Cycles64()));
        };
        const FVector Pos = Pawn->GetActorLocation();
        const auto* Batch = Pawn->FindComponentByClass<ULineBatchComponent>();
        const int32 Count = Batch ? Batch->BatchedLines.Num() : 0;
        int32 Green = 0, Red = 0;
        for (int32 I = 0; I < Count; ++I)
        {
            const auto& Line = Batch->BatchedLines[I];
            if (Line.Color == FLinearColor::Red)
            {
                ++Red;
                if (Stage == 2 || Stage == 9)
                    UE_LOG(LogTemp, Display, TEXT("event=debug_edge stage=%d a=%.3f:%.3f:%.3f b=%.3f:%.3f:%.3f"),
                        Stage, Line.Start.X, Line.Start.Y, Line.Start.Z, Line.End.X, Line.End.Y, Line.End.Z);
                continue;
            }
            if (Line.Color == FLinearColor::Green) ++Green;

            const double Floor = Pos.Z - Pawn->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
            UE_LOG(LogTemp, Display, TEXT("event=debug_line stage=%d green=%d origin=%d offset=%.2f level=%d end=%.2f:%.2f start=%.2f:%.2f"),
                Stage, Line.Color == FLinearColor::Green, FVector::Dist2D(Line.Start, Pos) < .01, Line.Start.Z - Floor,
                Line.End.Z == Line.Start.Z, Line.End.X, Line.End.Y, Line.Start.X, Line.Start.Y);
        }
        UE_LOG(LogTemp, Display, TEXT("event=debug_probe stage=%d lines=%d cursor=%d"), Stage, Green, PC->bShowMouseCursor);
        UE_LOG(LogTemp, Display, TEXT("event=debug_edges stage=%d red=%d total=%d"), Stage, Red, Count);
        switch (Stage++)
        {
        case 0: Login->StartSelfMove(World, 6000, 212, false); break;
        case 1: Key(EKeys::F3, IE_Pressed); break;
        case 2: Key(EKeys::F3, IE_Repeat); Key(EKeys::F3, IE_Pressed); break;
        case 3: Key(EKeys::F3, IE_Released); Login->StartSelfMove(World, 731, -4200, false); break;
        case 4: Key(EKeys::LeftControl, IE_Pressed); Key(EKeys::LeftControl, IE_Released); break;
        case 5: Key(EKeys::F3, IE_Pressed); Key(EKeys::F3, IE_Released); break;
        case 6: Key(EKeys::F3, IE_Pressed); Key(EKeys::F3, IE_Released); break;
        case 7: Login->StopSelfMove(World); break;
        case 13: return false;
        }
        return true;
    }), .1f);
 }));
}
#endif
