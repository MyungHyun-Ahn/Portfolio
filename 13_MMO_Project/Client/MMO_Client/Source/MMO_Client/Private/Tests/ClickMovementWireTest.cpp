#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING
#include "MMOSelfCharacter.h"
#include "MMOEntryPlayerController.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/FileManager.h"
#include "InputKeyEventArgs.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Widgets/SWindow.h"

namespace
{
SWidget* FindWidget(SWidget& Widget, FName Name)
{
	if (Widget.GetTag() == Name || Widget.GetType() == Name) return &Widget;
	auto* Children = Widget.GetChildren();
	for (int32 I = 0; Children && I < Children->Num(); ++I)
		if (auto* Found = FindWidget(Children->GetChildAt(I).Get(), Name)) return Found;
	return nullptr;
}
// Input starts at the actual local controller, not Slate/OS or a movement subsystem.
// The fixture never binds a key, calls a gameplay handler, or writes the Pawn's transform.
FAutoConsoleCommandWithWorld ClickWire(TEXT("MMO.Test.ClickMovement"), TEXT("Drive game keys and sample the possessed Pawn"),
 FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* Initial)
 {
	if (!Initial || !Initial->IsGameWorld() || !FParse::Param(FCommandLine::Get(), TEXT("ClickMovementWire"))) return;
	auto* GI = Initial->GetGameInstance();
	if (!GI) return;
	FString ClickPermit;
	if (!FParse::Value(FCommandLine::Get(), TEXT("ClickPermit="), ClickPermit) || ClickPermit.IsEmpty()) return;
	UE_LOG(LogTemp, Display, TEXT("event=click_permit path=%s"), *ClickPermit);
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(GI,
		[GI, ClickPermit, FirstHit = FVector::ZeroVector, MissStep = 0, FloorComponent = TWeakObjectPtr<UPrimitiveComponent>(),
			OriginalCollision = ECollisionEnabled::NoCollision, FocusStep = 0, Probe = 0, Stage = -1, Since = 0.,
			Frames = 0](float) mutable
	{
		auto* World = GI->GetWorld();
		auto* PC = World ? GI->GetFirstLocalPlayerController(World) : nullptr;
		auto* Self = PC ? Cast<AMMOSelfCharacter>(PC->GetPawn()) : nullptr;
		if (FParse::Param(FCommandLine::Get(), TEXT("LoadingFocusTest")) && World && World->URL.HasOption(TEXT("MMOEntry=")))
		{
			auto* Entry = Cast<AMMOEntryPlayerController>(PC);
			if (!Entry) return true;
			if (!Self && !FocusStep && Entry->IsMoveInputIgnored())
			{
				Entry->ViewportFocusChanged(false);
				++FocusStep;
				UE_LOG(LogTemp, Display, TEXT("event=loading_focus lost"));
			}
			if (Self && FocusStep == 1)
			{
				UE_LOG(LogTemp, Display, TEXT("event=loading_focus possessed cursor=%d blocked=%d"),
					Entry->bShowMouseCursor, GI->GetGameViewportClient()->IgnoreInput());
				Entry->ViewportFocusChanged(true);
				++FocusStep;
				return true;
			}
			if (FocusStep == 2)
			{
				if (GI->GetGameViewportClient()->IgnoreInput()) return true;
				++FocusStep;
			}
		}
		if (!Self || !World->URL.HasOption(TEXT("MMOEntry=")) || PC->IsMoveInputIgnored()) return true;
		auto* VC = GI->GetGameViewportClient();
		if (!VC || !VC->Viewport) return true;
		auto Key = [&](FKey K, EInputEvent E)
		{
			PC->InputKey(FInputKeyEventArgs(VC->Viewport, INPUTDEVICEID_NONE, K, E, FPlatformTime::Cycles64()));
		};
		const FVector P = Self->GetActorLocation();
		const double Now = World->GetTimeSeconds();
		const bool bRetarget = FParse::Param(FCommandLine::Get(), TEXT("RetargetHeld"));
		auto ObserveView = [&](const TCHAR* Phase)
		{
			FVector Eye;
			FRotator View;
			PC->GetPlayerViewPoint(Eye, View);
			FVector2D Pixel;
			const FIntPoint Size = VC->Viewport->GetSizeXY();
			const bool bProjected = PC->ProjectWorldLocationToScreen(P, Pixel);
			const FVector Offset = Eye - P;
			const auto Window = VC->GetWindow();
			const auto* Combat = Window ? FindWidget(*Window, TEXT("CombatPanel")) : nullptr;
			const auto* Map = Window ? FindWidget(*Window, TEXT("SMapMoveDebug")) : nullptr;
			const bool bPlayMode = !VC->IgnoreInput() && !VC->HideCursorDuringCapture()
				&& VC->GetMouseCaptureMode() == EMouseCaptureMode::CaptureDuringMouseDown;
			UE_LOG(LogTemp, Display,
				TEXT("event=fixed_view phase=%s xy=%.3f:%.3f center=%.3f offset=%.3f:%.3f:%.3f ")
				TEXT("angle=%.3f:%.3f:%.3f cursor=%d guide=%d combat=%d map=%d unlocked=%d play=%d"),
				Phase, P.X, P.Y, bProjected ? FVector2D::Distance(Pixel, FVector2D(Size.X * .5, Size.Y * .5)) : -1.,
				Offset.X, Offset.Y, Offset.Z, View.Yaw, View.Pitch, View.Roll, PC->bShowMouseCursor,
				Window && FindWidget(*Window, TEXT("MMOCenterGuide")), Combat && Combat->GetVisibility().IsVisible(),
				Map && Map->GetVisibility().IsVisible(), VC->GetMouseLockMode() == EMouseLockMode::DoNotLock, bPlayMode);
		};
		if (Stage == -1)
		{
			UE_LOG(LogTemp, Display, TEXT("event=click_wire ready controller=%s cursor=%d"),
				*PC->GetClass()->GetName(), PC->bShowMouseCursor);
		}
		else if (Stage == 0 && Probe < 11)
		{
			if (Now - Since < .12) return true;
			ObserveView(TEXT("rest"));
			const auto Root = Self->GetActorRotation();
			if (Probe == 0)
			{
				// Enclose the whole posed mesh, not just the head/ankle bone origins.
				const FBox Box = Self->GetMesh()->Bounds.GetBox();
				const FIntPoint Size = VC->Viewport->GetSizeXY();
				FBox2D UV(ForceInit);
				bool bProjected = true;
				for (int32 I = 0; I < 8; ++I)
				{
					const FVector Corner(I & 1 ? Box.Max.X : Box.Min.X, I & 2 ? Box.Max.Y : Box.Min.Y, I & 4 ? Box.Max.Z : Box.Min.Z);
					FVector2D Pixel;
					if (PC->ProjectWorldLocationToScreen(Corner, Pixel) && Size.X > 0 && Size.Y > 0)
						UV += FVector2D(Pixel.X / Size.X, Pixel.Y / Size.Y);
					else bProjected = false;
				}
				UE_LOG(LogTemp, Display, TEXT("event=self_frame size=%dx%d projected=%d bounds=%.5f:%.5f:%.5f:%.5f"),
					Size.X, Size.Y, bProjected && Box.GetSize().Z > 0, UV.Min.X, UV.Min.Y, UV.Max.X, UV.Max.Y);
			}
			UE_LOG(LogTemp, Display, TEXT("event=rest_pose root=%.4f:%.4f:%.4f mesh=%.4f"),
				Root.Yaw, Root.Pitch, Root.Roll, Self->GetMesh()->GetComponentRotation().Yaw);
			auto Axis = [&](FKey K) { PC->InputKey(FInputKeyEventArgs(VC->Viewport, INPUTDEVICEID_NONE, K, K == EKeys::MouseX ? 250.f : -60.f, World->GetDeltaSeconds(), 1, FPlatformTime::Cycles64())); };
			if (Probe == 10) UE_LOG(LogTemp, Display, TEXT("event=rest_inputs_done"));
			switch (Probe++)
			{
			case 0: Axis(EKeys::MouseX); break;
			case 1: Axis(EKeys::MouseY); break;
			case 2: break;
			case 3: Key(EKeys::LeftControl, IE_Pressed); break;
			case 4: Key(EKeys::LeftControl, IE_Repeat); break;
			case 5: Key(EKeys::RightControl, IE_Pressed); break;
			case 6: Key(EKeys::LeftControl, IE_Released); break;
			case 7: Key(EKeys::LeftControl, IE_Pressed); break;
			case 8: Key(EKeys::RightControl, IE_Released); break;
			case 9: Key(EKeys::LeftControl, IE_Released); Axis(EKeys::MouseX); Axis(EKeys::MouseY); break;
			}
			Since = Now;
			return true;
		}
		else if (Stage == 0 && Now - Since >= .30)
		{
			if (!IFileManager::Get().FileExists(*ClickPermit)) return true;
			int32 W, H;
			PC->GetViewportSize(W, H);
			if (W <= 0 || H <= 0) return true;
			// Remove only this test world's floor, then exercise a real press and held resample.
			if (bRetarget && MissStep < 2)
			{
				if (MissStep == 0)
				{
					FHitResult Floor;
					PC->SetMouseLocation(W * 3 / 4, H / 2);
					const TArray<TEnumAsByte<EObjectTypeQuery>> Ground{UEngineTypes::ConvertToObjectType(ECC_WorldStatic)};
					if (!PC->GetHitResultUnderCursorForObjects(Ground, false, Floor)) return false;
					FloorComponent = Floor.GetComponent();
					if (!FloorComponent.IsValid()) return false;
					OriginalCollision = FloorComponent->GetCollisionEnabled();
					FloorComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
					Key(EKeys::LeftMouseButton, IE_Pressed);
					Since = Now;
					++MissStep;
					return true;
				}
				if (!IFileManager::Get().FileExists(*(ClickPermit + TEXT(".floor"))))
				{
					UE_LOG(LogTemp, Display, TEXT("event=missing_floor held=%d"), PC->IsInputKeyDown(EKeys::LeftMouseButton));
					return true;
				}
				Key(EKeys::LeftMouseButton, IE_Released);
				FloorComponent->SetCollisionEnabled(OriginalCollision);
				++MissStep;
				Since = Now;
				return true;
			}
			// Find a real distant floor hit, leaving enough travel time to stop mid-route.
			PC->SetMouseLocation(W * 3 / 4, H / 2);
			FHitResult Hit;
			const TArray<TEnumAsByte<EObjectTypeQuery>> Ground{UEngineTypes::ConvertToObjectType(ECC_WorldStatic)};
			if (!PC->GetHitResultUnderCursorForObjects(Ground, false, Hit) || FVector::Dist2D(P, Hit.ImpactPoint) < 500.) return true;
			UE_LOG(LogTemp, Display, TEXT("event=click_wire press pawn=%u entity=%llu x=%.4f y=%.4f hitX=%.4f hitY=%.4f"),
				Self->GetUniqueID(), Self->GetNetEntityId(), P.X, P.Y, Hit.ImpactPoint.X, Hit.ImpactPoint.Y);
			FirstHit = Hit.ImpactPoint;
			Key(EKeys::LeftMouseButton, IE_Pressed);
		}
		else if (Stage == 1 && Probe == 11 && Now - Since >= .15)
		{
			ObserveView(TEXT("moving"));
			PC->InputKey(FInputKeyEventArgs(VC->Viewport, INPUTDEVICEID_NONE, EKeys::MouseX, -450.f, World->GetDeltaSeconds(), 1, FPlatformTime::Cycles64()));
			PC->InputKey(FInputKeyEventArgs(VC->Viewport, INPUTDEVICEID_NONE, EKeys::MouseY, 136.f, World->GetDeltaSeconds(), 1, FPlatformTime::Cycles64()));
			Key(EKeys::RightControl, IE_Pressed);
			++Probe;
			return true;
		}
		else if (Stage == 1 && Probe == 12 && Now - Since >= .30)
		{
			ObserveView(TEXT("moving_input"));
			UE_LOG(LogTemp, Display, TEXT("event=held_input held=%d mesh=%.4f"), PC->IsInputKeyDown(EKeys::LeftMouseButton),
				Self->GetMesh()->GetComponentRotation().Yaw);
			Key(EKeys::RightControl, IE_Released);
			++Probe;
			return true;
		}
		else if (Stage == 1 && bRetarget && Probe == 13)
		{
			if (FVector::Dist2D(P, FirstHit) > 2.) return true;
			int32 W, H;
			PC->GetViewportSize(W, H);
			PC->SetMouseLocation(W / 4, H / 2);
			++Probe;
			return true;
		}
		else if (Stage == 1 && bRetarget && Probe == 14)
		{
			FHitResult Hit;
			const TArray<TEnumAsByte<EObjectTypeQuery>> Ground{UEngineTypes::ConvertToObjectType(ECC_WorldStatic)};
			if (!PC->GetHitResultUnderCursorForObjects(Ground, false, Hit)) return false;
			UE_LOG(LogTemp, Display, TEXT("event=held_target x=%.3f y=%.3f hitX=%.3f hitY=%.3f"),
				P.X, P.Y, Hit.ImpactPoint.X, Hit.ImpactPoint.Y);
			++Probe;
			return true;
		}
		else if (Stage == 1 && bRetarget && Probe == 15)
		{
			if (!IFileManager::Get().FileExists(*(ClickPermit + TEXT(".blur")))) return true;
			CastChecked<AMMOEntryPlayerController>(PC)->ViewportFocusChanged(false);
			// 포커스를 가져간 UI의 입력 모드를 복귀 시 실제로 되돌리는지 확인한다.
			PC->SetInputMode(FInputModeUIOnly());
			UE_LOG(LogTemp, Display, TEXT("event=held_blur held=%d"), PC->IsInputKeyDown(EKeys::LeftMouseButton));
			++Probe;
			return true;
		}
		else if (Stage == 1 && bRetarget && Probe == 16)
		{
			if (!IFileManager::Get().FileExists(*(ClickPermit + TEXT(".restore")))) return true;
			CastChecked<AMMOEntryPlayerController>(PC)->ViewportFocusChanged(true);
			++Probe;
			Since = Now;
			return true;
		}
		else if (Stage == 1 && Now - Since >= .45)
		{
			ObserveView(TEXT("release"));
			UE_LOG(LogTemp, Display, TEXT("event=click_wire release pawn=%u x=%.4f y=%.4f held=%d mesh=%.4f"),
				Self->GetUniqueID(), P.X, P.Y, PC->IsInputKeyDown(EKeys::LeftMouseButton), Self->GetMesh()->GetComponentRotation().Yaw);
			Key(EKeys::LeftMouseButton, IE_Released);
		}
		else if (Stage == 2 && Now - Since >= .35)
		{
			Key(EKeys::SpaceBar, IE_Pressed);
			UE_LOG(LogTemp, Display, TEXT("event=click_wire stop pawn=%u x=%.4f y=%.4f"), Self->GetUniqueID(), P.X, P.Y);
		}
		else if (Stage == 3) Key(EKeys::SpaceBar, IE_Released);
		else if (Stage == 4 && Now - Since >= .25)
		{
			UE_LOG(LogTemp, Display, TEXT("event=click_wire settled pawn=%u x=%.4f y=%.4f mesh=%.4f"),
				Self->GetUniqueID(), P.X, P.Y, Self->GetMesh()->GetComponentRotation().Yaw);
			if (++Frames == 4)
			{
				ObserveView(TEXT("settled"));
				return false;
			}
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
