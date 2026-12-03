#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING
#include "MMOSelfCharacter.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "InputKeyEventArgs.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{
// Input starts at the actual local controller, not Slate/OS or a movement subsystem.
// The fixture never binds a key, calls a gameplay handler, or writes the Pawn's transform.
FAutoConsoleCommandWithWorld ClickWire(TEXT("MMO.Test.ClickMovement"), TEXT("Drive game keys and sample the possessed Pawn"),
 FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* Initial)
 {
	if (!Initial || !Initial->IsGameWorld() || !FParse::Param(FCommandLine::Get(), TEXT("ClickMovementWire"))) return;
	auto* GI = Initial->GetGameInstance();
	if (!GI) return;
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(GI, [GI, Stage = -1, Since = 0., Frames = 0](float) mutable
	{
		auto* World = GI->GetWorld();
		auto* PC = World ? GI->GetFirstLocalPlayerController(World) : nullptr;
		auto* Self = PC ? Cast<AMMOSelfCharacter>(PC->GetPawn()) : nullptr;
		if (!Self || !World->URL.HasOption(TEXT("MMOEntry=")) || PC->IsMoveInputIgnored()) return true;
		auto* VC = GI->GetGameViewportClient();
		if (!VC || !VC->Viewport) return true;
		auto Key = [&](FKey K, EInputEvent E)
		{
			PC->InputKey(FInputKeyEventArgs(VC->Viewport, INPUTDEVICEID_NONE, K, E, FPlatformTime::Cycles64()));
		};
		const FVector P = Self->GetActorLocation();
		const double Now = World->GetTimeSeconds();
		if (Stage == -1)
		{
			UE_LOG(LogTemp, Display, TEXT("event=click_wire ready controller=%s"), *PC->GetClass()->GetName());
		}
		else if (Stage == 0 && Now - Since >= .30)
		{
			int32 W, H;
			PC->GetViewportSize(W, H);
			if (W <= 0 || H <= 0) return true;
			// Find a real distant floor hit, leaving enough travel time to stop mid-route.
			PC->SetMouseLocation(W * 3 / 4, H / 8);
			FHitResult Hit;
			const TArray<TEnumAsByte<EObjectTypeQuery>> Ground{UEngineTypes::ConvertToObjectType(ECC_WorldStatic)};
			if (!PC->GetHitResultUnderCursorForObjects(Ground, false, Hit) || FVector::Dist2D(P, Hit.ImpactPoint) < 500.) return true;
			UE_LOG(LogTemp, Display, TEXT("event=click_wire press pawn=%u entity=%llu x=%.4f y=%.4f hitX=%.4f hitY=%.4f"), Self->GetUniqueID(), Self->GetNetEntityId(), P.X, P.Y, Hit.ImpactPoint.X, Hit.ImpactPoint.Y);
			Key(EKeys::LeftMouseButton, IE_Pressed);
		}
		else if (Stage == 1 && Now - Since >= .45)
		{
			UE_LOG(LogTemp, Display, TEXT("event=click_wire release pawn=%u x=%.4f y=%.4f held=%d"), Self->GetUniqueID(), P.X, P.Y, PC->IsInputKeyDown(EKeys::LeftMouseButton));
			Key(EKeys::LeftMouseButton, IE_Released);
		}
		else if (Stage == 2 && Now - Since >= .35)
		{
			Key(EKeys::S, IE_Pressed);
			UE_LOG(LogTemp, Display, TEXT("event=click_wire stop pawn=%u x=%.4f y=%.4f"), Self->GetUniqueID(), P.X, P.Y);
		}
		else if (Stage == 3) Key(EKeys::S, IE_Released);
		else if (Stage == 4 && Now - Since >= .25)
		{
			UE_LOG(LogTemp, Display, TEXT("event=click_wire settled pawn=%u x=%.4f y=%.4f"), Self->GetUniqueID(), P.X, P.Y);
			if (++Frames == 4) return false;
			Since = Now;
			return true;
		}
		else return true;
		++Stage;
		Since = Now;
		return true;
	}));
 }));
}
#endif
