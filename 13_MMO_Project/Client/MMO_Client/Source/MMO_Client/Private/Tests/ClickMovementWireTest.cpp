#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING
#include "MMOSelfCharacter.h"
#include "MMOEntryPlayerController.h"
#include "Camera/CameraComponent.h"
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
#include "Widgets/SViewport.h"

namespace
{
SWidget* FindGuide(SWidget& Widget)
{
	if (Widget.GetTag() == TEXT("MMOCenterGuide")) return &Widget;
	auto* Children = Widget.GetChildren();
	for (int32 I = 0; Children && I < Children->Num(); ++I)
		if (auto* Found = FindGuide(Children->GetChildAt(I).Get())) return Found;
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
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(GI, [GI, ClickPermit, MissStep = 0, FloorComponent = TWeakObjectPtr<UPrimitiveComponent>(), OriginalCollision = ECollisionEnabled::NoCollision, FocusStep = 0, Probe = 0, Stage = -1, Since = 0., Frames = 0](float) mutable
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
				UE_LOG(LogTemp, Display, TEXT("event=loading_focus possessed cursor=%d"), Entry->bShowMouseCursor);
				Entry->ViewportFocusChanged(true);
				++FocusStep;
				return true;
			}
			if (FocusStep == 2)
			{
				if (Entry->bShowMouseCursor) return true;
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
		const bool bForward = FParse::Param(FCommandLine::Get(), TEXT("ForwardClick"));
		auto ObserveOptics = [&]()
		{
			const auto* Camera = Self->FindComponentByClass<UCameraComponent>();
			const FVector Eye = Camera->GetComponentLocation();
			const auto View = Camera->GetComponentRotation();
			FHitResult Floor;
			if (World->LineTraceSingleByObjectType(Floor, P, P - FVector(0, 0, 10000),
				FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams(NAME_None, false, Self)))
				UE_LOG(LogTemp, Display, TEXT("event=optics eye=%.5f:%.5f:%.5f view=%.5f:%.5f floor=%.5f"),
					Eye.X, Eye.Y, Eye.Z, View.Yaw, View.Pitch, Floor.ImpactPoint.Z);
		};
		if (Stage == -1)
		{
			ObserveOptics();
			UE_LOG(LogTemp, Display, TEXT("event=click_wire ready controller=%s cursor=%d"), *PC->GetClass()->GetName(), PC->bShowMouseCursor);
		}
		else if (Stage == 0 && Probe < (bForward ? 3 : 10))
		{
			if (Now - Since < .12) return true;
			// No Ctrl transition or legal press until the TCP peer clears the look-only phase.
			if (Probe == 3 && !IFileManager::Get().FileExists(*ClickPermit)) return true;
			auto* Camera = Self->FindComponentByClass<UCameraComponent>();
			if (!Camera) return false;
			const auto Root = Self->GetActorRotation(), View = Camera->GetComponentRotation();
			auto Window = VC->GetWindow();
			auto* Guide = Window ? FindGuide(*Window) : nullptr;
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
			if (Guide && Probe == 0)
			{
				const auto& G = Guide->GetCachedGeometry();
				const auto& V = VC->GetGameViewportWidget()->GetCachedGeometry();
				const auto Offset = G.LocalToAbsolute(G.GetLocalSize() * .5f) - V.LocalToAbsolute(V.GetLocalSize() * .5f);
				UE_LOG(LogTemp, Display, TEXT("event=guide_layout error=%.3f size=%.3f:%.3f"), Offset.Size(), G.GetLocalSize().X, G.GetLocalSize().Y);
			}
			UE_LOG(LogTemp, Display, TEXT("event=guide step=%d transparent=%d"), Probe,
				Guide && Guide->GetVisibility() == EVisibility::HitTestInvisible);
			UE_LOG(LogTemp, Display, TEXT("event=look_probe step=%d cursor=%d root=%.4f:%.4f:%.4f view=%.4f:%.4f mesh=%.4f"),
				Probe, PC->bShowMouseCursor, Root.Yaw, Root.Pitch, Root.Roll, View.Yaw, View.Pitch, Self->GetMesh()->GetComponentRotation().Yaw);
			auto Axis = [&](FKey K) { PC->InputKey(FInputKeyEventArgs(VC->Viewport, INPUTDEVICEID_NONE, K, K == EKeys::MouseX ? 250.f : -60.f, World->GetDeltaSeconds(), 1, FPlatformTime::Cycles64())); };
			switch (Probe++)
			{
			case 0: Axis(EKeys::MouseX); break;
			case 1: Axis(EKeys::MouseY); break;
			case 2: break; // Camera only; peer fences the first click.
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
			if (bForward && MissStep < 2)
			{
				if (MissStep == 0)
				{
					FHitResult Floor;
					if (!World->LineTraceSingleByObjectType(Floor, P, P - FVector(0, 0, 10000),
						FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams(NAME_None, false, Self))) return false;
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
			UE_LOG(LogTemp, Display, TEXT("event=click_wire press pawn=%u entity=%llu x=%.4f y=%.4f hitX=%.4f hitY=%.4f"), Self->GetUniqueID(), Self->GetNetEntityId(), P.X, P.Y, Hit.ImpactPoint.X, Hit.ImpactPoint.Y);
			if (bForward)
			{
				ObserveOptics();
				const auto View = Self->FindComponentByClass<UCameraComponent>()->GetComponentRotation();
				UE_LOG(LogTemp, Display, TEXT("event=forward_press yaw=%.4f pitch=%.4f capture=%d"), View.Yaw, View.Pitch,
					VC->GetMouseCaptureMode() == EMouseCaptureMode::CapturePermanently_IncludingInitialMouseDown);
			}
			Key(EKeys::LeftMouseButton, IE_Pressed);
		}
		else if (Stage == 1 && bForward && Probe == 3 && Now - Since >= .25)
		{
			PC->InputKey(FInputKeyEventArgs(VC->Viewport, INPUTDEVICEID_NONE, EKeys::MouseX, -450.f, World->GetDeltaSeconds(), 1, FPlatformTime::Cycles64()));
			PC->InputKey(FInputKeyEventArgs(VC->Viewport, INPUTDEVICEID_NONE, EKeys::MouseY, 136.f, World->GetDeltaSeconds(), 1, FPlatformTime::Cycles64()));
			++Probe;
			return true;
		}
		// The peer holds the ACK until this sample. Let prediction finish the first
		// leg so its moving eye cannot drift between this observation and resampling.
		else if (Stage == 1 && bForward && Probe == 4 && Now - Since >= 2.0)
		{
			ObserveOptics();
			UE_LOG(LogTemp, Display, TEXT("event=forward_turn pawn=%u x=%.4f y=%.4f yaw=%.4f mesh=%.4f"), Self->GetUniqueID(), P.X, P.Y,
				Self->FindComponentByClass<UCameraComponent>()->GetComponentRotation().Yaw, Self->GetMesh()->GetComponentRotation().Yaw);
			++Probe;
			return true;
		}
		else if (Stage == 1 && bForward && !IFileManager::Get().FileExists(*(ClickPermit + TEXT(".release")))) return true;
		else if (Stage == 1 && bForward && Probe == 5)
		{
			CastChecked<AMMOEntryPlayerController>(PC)->ViewportFocusChanged(false);
			UE_LOG(LogTemp, Display, TEXT("event=guide_blur present=%d"), FindGuide(*VC->GetWindow()) != nullptr);
			UE_LOG(LogTemp, Display, TEXT("event=forward_focus lost held=%d"), PC->IsInputKeyDown(EKeys::LeftMouseButton));
			++Probe;
			Since = Now;
			return true;
		}
		else if (Stage == 1 && bForward && Probe == 6 && Now - Since >= .25)
		{
			CastChecked<AMMOEntryPlayerController>(PC)->ViewportFocusChanged(true);
			UE_LOG(LogTemp, Display, TEXT("event=guide_refocus present=%d"), FindGuide(*VC->GetWindow()) != nullptr);
			++Probe;
			return true;
		}
		else if (Stage == 1 && Now - Since >= .45 && FParse::Param(FCommandLine::Get(), TEXT("ToggleHeld")) && Probe == 10)
		{
			const auto Before = Self->GetMesh()->GetComponentRotation();
			Key(EKeys::RightControl, IE_Pressed);
			UE_LOG(LogTemp, Display, TEXT("event=moving_toggle before=%.4f after=%.4f"), Before.Yaw, Self->GetMesh()->GetComponentRotation().Yaw);
			++Probe;
			Since = Now;
			return true;
		}
		else if (Stage == 1 && Probe == 11 && Now - Since >= .12)
		{
			UE_LOG(LogTemp, Display, TEXT("event=held_toggle cursor=%d held=%d"), PC->bShowMouseCursor, PC->IsInputKeyDown(EKeys::LeftMouseButton));
			Key(EKeys::RightControl, IE_Released);
			int32 W, H; PC->GetViewportSize(W, H); PC->SetMouseLocation(W / 4, H / 2);
			++Probe;
			Since = Now;
			return true;
		}
		else if (Stage == 1 && Now - Since >= .45)
		{
			UE_LOG(LogTemp, Display, TEXT("event=click_wire release pawn=%u x=%.4f y=%.4f held=%d mesh=%.4f"), Self->GetUniqueID(), P.X, P.Y, PC->IsInputKeyDown(EKeys::LeftMouseButton), Self->GetMesh()->GetComponentRotation().Yaw);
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
			UE_LOG(LogTemp, Display, TEXT("event=click_wire settled pawn=%u x=%.4f y=%.4f mesh=%.4f"), Self->GetUniqueID(), P.X, P.Y, Self->GetMesh()->GetComponentRotation().Yaw);
			if (++Frames == 4)
			{
				if (bForward)
				{
					PC->InputKey(FInputKeyEventArgs(VC->Viewport, INPUTDEVICEID_NONE, EKeys::MouseY, -1000.f, World->GetDeltaSeconds(), 1, FPlatformTime::Cycles64()));
					auto* C = Self->FindComponentByClass<UCameraComponent>();
					UE_LOG(LogTemp, Display, TEXT("event=steep_orbit behind=%.3f"), FVector::DotProduct(P - C->GetComponentLocation(), FRotator(0, C->GetComponentRotation().Yaw, 0).Vector()));
				}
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
