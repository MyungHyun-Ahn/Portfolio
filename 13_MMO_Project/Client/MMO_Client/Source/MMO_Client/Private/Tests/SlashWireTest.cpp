#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING
#include "Animation/AnimSingleNodeInstance.h"
#include "Animation/AnimationAsset.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/WidgetComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "Engine/StaticMeshActor.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/WorldSettings.h"
#include "NiagaraActor.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "UnrealClient.h"
#include "HAL/IConsoleManager.h"
#include "HAL/FileManager.h"
#include "InputKeyEventArgs.h"
#include "MMOSelfCharacter.h"
#include "NearbyMonster.h"
#include "Widgets/SWindow.h"
#include "Engine/Texture.h"
#include "UObject/UObjectIterator.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/FileHelper.h"
#include "Components/BoxComponent.h"
#include "Slate/WidgetRenderer.h"
#include "Engine/TextureRenderTarget2D.h"
#include "ImageUtils.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Input/SButton.h"
#include "Framework/Application/SlateApplication.h"

namespace
{
SWidget* FindTagged(SWidget& Widget, FName Tag)
{
	if (Widget.GetTag() == Tag) return &Widget;
	auto* Children = Widget.GetChildren();
	for (int32 I = 0; Children && I < Children->Num(); ++I)
	{
		if (auto* Found = FindTagged(*Children->GetChildAt(I), Tag)) return Found;
	}
	return {};
}

FString ReadLabel(SWidget& Widget, FName Tag)
{
	auto* Label = static_cast<STextBlock*>(FindTagged(Widget, Tag));
	return Label ? Label->GetText().ToString() : FString();
}

void ObserveSelection(APlayerController& PC, UGameViewportClient& View, int32 Step, const FString& Permit,
	TWeakObjectPtr<USkeletalMeshComponent>& FirstNearProxy)
{
	const auto Window = View.GetWindow();
	if (!Window)
	{
		return;
	}
	for (TActorIterator<ANearbyMonster> It(PC.GetWorld()); It; ++It)
	{
		const auto* Box = It->FindComponentByClass<UBoxComponent>();
		if (!Box)
		{
			continue;
		}
		FBox2D Rect(ForceInit);
		const FBox Bounds = Box->Bounds.GetBox();
		for (int32 Corner = 0; Corner < 8; ++Corner)
		{
			const FVector Point(Corner & 1 ? Bounds.Max.X : Bounds.Min.X, Corner & 2 ? Bounds.Max.Y : Bounds.Min.Y,
				Corner & 4 ? Bounds.Max.Z : Bounds.Min.Z);
			FVector2D Pixel;
			if (PC.ProjectWorldLocationToScreen(Point, Pixel))
			{
				Rect += Pixel;
			}
		}
		TInlineComponentArray<UPrimitiveComponent*> Parts(*It);
		int32 DepthCount = 0;
		for (const auto* Part : Parts)
		{
			if (Part->bRenderCustomDepth)
			{
				++DepthCount;
			}
		}
		if (It->GetEntityId() == 99)
		{
			int32 ProxyCount = 0;
			bool bSame = false;
			bool bVisible = false;
			for (auto* Part : Parts)
			{
				auto* Proxy = Cast<USkeletalMeshComponent>(Part);
				if (Proxy && Cast<USkeletalMeshComponent>(Proxy->GetAttachParent()))
				{
					++ProxyCount;
					if (FirstNearProxy.IsExplicitlyNull())
					{
						FirstNearProxy = Proxy;
					}
					bSame = FirstNearProxy.Get() == Proxy;
					bVisible = Proxy->IsVisible();
				}
			}
			UE_LOG(LogTemp, Display, TEXT("event=near_proxy step=%d count=%d same=%d visible=%d"), Step, ProxyCount, bSame, bVisible);
		}
		UE_LOG(LogTemp, Display, TEXT("event=selection_actor step=%d id=%llu hp=%u depth=%d rect=%.0f:%.0f:%.0f:%.0f"),
			Step, It->GetEntityId(), It->GetHp(), DepthCount, Rect.Min.X, Rect.Min.Y, Rect.Max.X, Rect.Max.Y);
	}
	UE_LOG(LogTemp, Display, TEXT("event=selection_view step=%d sword=%d target=[%s]"), Step,
		PC.CurrentMouseCursor == EMouseCursor::Crosshairs, *ReadLabel(*Window, TEXT("SlashTargetName")));
	FScreenshotRequest::RequestScreenshot(Permit + FString::Printf(TEXT("-view-%02d.png"), Step), false, false);
}

void ClickSelectionOverlay(UGameViewportClient& View)
{
	auto& Slate = FSlateApplication::Get();
	const auto Position = Slate.GetCursorPos();
	const TSet<FKey> Pressed{EKeys::LeftMouseButton};
	const TSet<FKey> Released;
	const FPointerEvent Down(0, Position, Position, Pressed, EKeys::LeftMouseButton, 0.f, Slate.GetModifierKeys());
	const FPointerEvent Up(0, Position, Position, Released, EKeys::LeftMouseButton, 0.f, Slate.GetModifierKeys());
	Slate.ProcessMouseButtonDownEvent(View.GetWindow()->GetNativeWindow(), Down);
	Slate.ProcessMouseButtonUpEvent(Up);
}

void CapturePanel(SWindow& Window, const FString& Path)
{
	if (auto* Panel = FindTagged(Window, TEXT("CombatPanel")))
	{
		FWidgetRenderer Renderer(true);
		auto* Target = Renderer.DrawWidget(Panel->AsShared(), FVector2D(1280, 720));
		TUniquePtr<FArchive> Output(IFileManager::Get().CreateFileWriter(*Path));
		if (Target && Output) FImageUtils::ExportRenderTarget2DAsPNG(Target, *Output);
	}
}

FString Pose(AActor* Actor, const TCHAR* Role)
{
	const auto* Mesh = Actor ? Actor->FindComponentByClass<USkeletalMeshComponent>() : nullptr;
	auto* Node = Mesh ? Mesh->GetSingleNodeInstance() : nullptr;
	const FString Asset = GetNameSafe(Node ? Node->GetCurrentAsset() : nullptr);
	if (Asset == TEXT("MM_Attack_01"))
	{
		const FVector Hand = Mesh->GetSocketTransform(TEXT("hand_r"), RTS_Component).GetLocation();
		UE_LOG(LogTemp, Display, TEXT("event=slash_hand role=%s time=%.3f hand=%.2f:%.2f:%.2f"),
			Role, Node->GetCurrentTime(), Hand.X, Hand.Y, Hand.Z);
	}
	return Asset;
}

FAutoConsoleCommandWithWorld SlashWire(TEXT("MMO.Test.Slash"), TEXT("베기 입력과 표시 관찰"),
 FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* Initial)
 {
	if (!Initial || !Initial->IsGameWorld()) return;
	FString Permit;
	if (!FParse::Value(FCommandLine::Get(), TEXT("SlashPermit="), Permit)) return;
	auto* GI = Initial->GetGameInstance();
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(GI,
		[GI, Permit, Pressed = false, Last = FString(), Step = 1, LastReady = -1, Captured = false, SpinShot = -1,
			SavedMaxDelta = 0.f, LastSpinReady = -1, LastFireballReady = -1, LastPillarReady = -1, Overlay = TSharedPtr<SButton>(),
			WatchedArea = TWeakObjectPtr<AActor>(), WatchedProjectile = TOptional<TWeakObjectPtr<AActor>>(), FirstNearProxy = TWeakObjectPtr<USkeletalMeshComponent>()](float) mutable
	{
		if (WatchedProjectile.IsSet() && !WatchedProjectile.GetValue().IsValid())
		{
			UE_LOG(LogTemp, Display, TEXT("event=projectile_teardown area_alive=%d"), WatchedArea.IsValid());
			FPlatformMisc::RequestExit(false);
			return false;
		}
		auto* World = GI->GetWorld();
		auto* PC = World ? GI->GetFirstLocalPlayerController(World) : nullptr;
		auto* Self = PC ? Cast<AMMOSelfCharacter>(PC->GetPawn()) : nullptr;
		auto* View = GI->GetGameViewportClient();
		if (!Self || PC->IsMoveInputIgnored() || !View || !View->Viewport) return true;
		auto Key = [&](FKey K, EInputEvent E)
		{
			PC->InputKey(FInputKeyEventArgs(View->Viewport, INPUTDEVICEID_NONE, K, E, FPlatformTime::Cycles64()));
		};
		auto AimAtMonster = [&](uint64 Id)
		{
			for (TActorIterator<ANearbyMonster> It(World); It; ++It)
			{
				if (It->GetEntityId() != Id) continue;
				FVector2D Pixel;
				const auto* Box = It->FindComponentByClass<UBoxComponent>();
				if (!Box || !PC->ProjectWorldLocationToScreen(Box->Bounds.Origin, Pixel)) return false;
				PC->SetMouseLocation(FMath::RoundToInt(Pixel.X), FMath::RoundToInt(Pixel.Y));
				return true;
			}
			return false;
		};
		const TArray<TEnumAsByte<EObjectTypeQuery>> GroundObjects{UEngineTypes::ConvertToObjectType(ECC_WorldStatic)};
		if (Step > 0)
		{
			FString Cmd;
			const FString File = Permit + FString::FromInt(Step);
			if (IFileManager::Get().FileExists(*File) && FFileHelper::LoadFileToString(Cmd, *File))
			{
				if (Cmd == TEXT("far") || Cmd == TEXT("near"))
				{
					if (!AimAtMonster(Cmd == TEXT("far") ? 88 : 99)) return true;
				}
				else if (Cmd == TEXT("observe"))
				{
					ObserveSelection(*PC, *View, Step, Permit, FirstNearProxy);
				}
				else if (Cmd == TEXT("overlay"))
				{
					Overlay = SNew(SButton).OnClicked_Lambda([]()
					{
						UE_LOG(LogTemp, Display, TEXT("event=selection_ui_clicked"));
						return FReply::Handled();
					});
					View->AddViewportWidgetContent(Overlay.ToSharedRef(), 100);
				}
				else if (Cmd == TEXT("ui_click") && Overlay && View->GetWindow())
				{
					ClickSelectionOverlay(*View);
				}
				else if (Cmd == TEXT("uncover") && Overlay)
				{
					View->RemoveViewportWidgetContent(Overlay.ToSharedRef());
					Overlay.Reset();
				}
				else if (Cmd == TEXT("click"))
				{
					FHitResult Ground;
					if (PC->GetHitResultUnderCursorForObjects(GroundObjects, false, Ground))
					{
						UE_LOG(LogTemp, Display, TEXT("event=selection_ground step=%d x=%d y=%d"), Step,
							FMath::RoundToInt(Ground.ImpactPoint.X), FMath::RoundToInt(Ground.ImpactPoint.Y));
					}
					Key(EKeys::LeftMouseButton, IE_Pressed);
					Key(EKeys::LeftMouseButton, IE_Released);
				}
				else if (Cmd == TEXT("pillar_aim") || Cmd == TEXT("pillar_far"))
				{
					const auto Offset = Cmd == TEXT("pillar_far") ? FVector(0, 1050, 0) : FVector(215, -310, 0);
					const FVector Target = Self->GetActorLocation() + Offset;
					FVector2D Pixel;
					if (!PC->ProjectWorldLocationToScreen(FVector(Target.X, Target.Y, 0), Pixel)) return false;
					PC->SetMouseLocation(FMath::RoundToInt(Pixel.X), FMath::RoundToInt(Pixel.Y));
				}
				else if (Cmd == TEXT("ahead"))
				{
					int32 W, H;
					PC->GetViewportSize(W, H);
					PC->SetMouseLocation(W / 2, H / 4);
				}
				else if (Cmd == TEXT("capture") && View->GetWindow())
				{
					CapturePanel(*View->GetWindow(), Permit + TEXT("-ui.png"));
				}
				else if (Cmd == TEXT("spin_capture"))
				{
					// 촬영 지연이 다음 시뮬레이션 프레임을 건너뛰지 않게 한다.
					SavedMaxDelta = World->GetWorldSettings()->MaxUndilatedFrameTime;
					World->GetWorldSettings()->MaxUndilatedFrameTime = 1.f / 60.f;
					SpinShot = 0;
					FScreenshotRequest::RequestScreenshot(Permit + TEXT("-spin-base.png"), false, false);
				}
				else if (Cmd == TEXT("spin_done")) World->GetWorldSettings()->MaxUndilatedFrameTime = SavedMaxDelta;
				else if (Cmd == TEXT("finish")) FPlatformMisc::RequestExit(false);
				else if (Cmd == TEXT("corner")) PC->SetMouseLocation(8, 8);
				else if (Cmd == TEXT("stop")) { Key(EKeys::SpaceBar, IE_Pressed); Key(EKeys::SpaceBar, IE_Released); }
				else if (Cmd == TEXT("rmb")) { Key(EKeys::RightMouseButton, IE_Pressed); Key(EKeys::RightMouseButton, IE_Released); }
				else if (Cmd == TEXT("q")) { Key(EKeys::Q, IE_Pressed); Key(EKeys::Q, IE_Released); }
				else if (Cmd == TEXT("w") || Cmd == TEXT("e") || Cmd == TEXT("s") || Cmd == TEXT("r"))
				{
					FHitResult Ground;
					if (PC->GetHitResultUnderCursorForObjects(GroundObjects, false, Ground))
					{
						UE_LOG(LogTemp, Display, TEXT("event=skill_ground step=%d x=%d y=%d"), Step,
							FMath::RoundToInt(Ground.ImpactPoint.X), FMath::RoundToInt(Ground.ImpactPoint.Y));
					}
					const FKey SkillKey = Cmd == TEXT("w") ? EKeys::W : (Cmd == TEXT("e") ? EKeys::E : (Cmd == TEXT("s") ? EKeys::S : EKeys::R));
					for (auto Event : {IE_Pressed, IE_Repeat, IE_Released})
					{
						Key(SkillKey, Event);
					}
				}
				else if (Cmd == TEXT("sky"))
				{
					FHitResult Floor;
					if (!PC->GetHitResultUnderCursorForObjects(GroundObjects, false, Floor) || !Floor.GetComponent()) return false;
					Floor.GetComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				}
				else if (Cmd == TEXT("hold")) Key(EKeys::LeftMouseButton, IE_Pressed);
				else if (Cmd == TEXT("release")) Key(EKeys::LeftMouseButton, IE_Released);
				else if (Cmd == TEXT("a") || Cmd == TEXT("repeat") || Cmd == TEXT("sky_a"))
				{
					if (Cmd == TEXT("sky_a"))
					{
						FHitResult Ground;
						const bool bHit = PC->GetHitResultUnderCursorForObjects(GroundObjects, false, Ground);
						UE_LOG(LogTemp, Display, TEXT("event=spin_ground step=%d hit=%d"), Step, bHit);
					}
					if (Cmd != TEXT("repeat"))
					{
						Key(EKeys::A, IE_Pressed);
					}
					Key(EKeys::A, IE_Repeat);
					Key(EKeys::A, IE_Released);
				}
				else if (Cmd == TEXT("areas") || Cmd == TEXT("watch_area"))
				{
					int32 Count = 0;
					for (TActorIterator<AStaticMeshActor> It(World); It; ++It)
					{
						if (!It->ActorHasTag(TEXT("SkillAreaEffect"))) continue;
						if (Cmd == TEXT("watch_area")) WatchedArea = *It;
						const auto P = It->GetActorLocation();
						const auto* Mesh = It->GetStaticMeshComponent();
						UE_LOG(LogTemp, Display, TEXT("event=area_view step=%d x=%.0f y=%.0f radius=%.0f visible=%d transient=%d decals=%d"),
							Step, P.X, P.Y, Mesh->Bounds.BoxExtent.X, Mesh->IsVisible() && !It->IsHidden(), It->HasAnyFlags(RF_Transient), Mesh->bReceivesDecals);
						++Count;
					}
					for (TActorIterator<ANearbyMonster> It(World); It; ++It)
					{
						if (It->GetEntityId() == 101)
							UE_LOG(LogTemp, Display, TEXT("event=area_hp step=%d hp=%u"), Step, It->GetHp());
					}
					UE_LOG(LogTemp, Display, TEXT("event=area_count step=%d count=%d"), Step, Count);
				}
				else if (Cmd == TEXT("pillar_photo"))
					FScreenshotRequest::RequestScreenshot(Permit + TEXT("-pillar.png"), false, false);
				else if (Cmd == TEXT("projectiles") || Cmd == TEXT("watch_teardown"))
				{
					int32 Count = 0;
					for (TActorIterator<AStaticMeshActor> It(World); It; ++It)
					{
						if (!It->ActorHasTag(TEXT("SkillProjectile"))) continue;
						if (Cmd == TEXT("watch_teardown")) WatchedProjectile.Emplace(*It);
						const auto P = It->GetActorLocation();
						const double Radius = It->GetStaticMeshComponent()->Bounds.BoxExtent.X;
						const auto* Flame = It->FindComponentByClass<UNiagaraComponent>();
						const auto Forward = Flame ? Flame->GetForwardVector() : FVector::ZeroVector;
						UE_LOG(LogTemp, Display, TEXT("event=projectile_view step=%d x=%.1f y=%.1f radius=%.1f transient=%d actor_yaw=%.1f flame_x=%.3f flame_y=%.3f"),
							Step, P.X, P.Y, Radius, It->HasAnyFlags(RF_Transient), It->GetActorRotation().Yaw, Forward.X, Forward.Y);
						++Count;
					}
					UE_LOG(LogTemp, Display, TEXT("event=projectile_count step=%d count=%d"), Step, Count);
				}
				else if (Cmd == TEXT("disabled"))
					for (auto K : {EKeys::D,EKeys::F})
					{ Key(K, IE_Pressed); Key(K, IE_Released); }
				if (Cmd == TEXT("rmb") && View->GetWindow())
				{
					UE_LOG(LogTemp, Display, TEXT("event=rmb_target step=%d label=[%s]"),
						Step, *ReadLabel(*View->GetWindow(), TEXT("SlashTargetName")));
				}
				UE_LOG(LogTemp, Display, TEXT("event=slash_command step=%d cmd=%s"), Step, *Cmd);
				++Step;
			}
		}
		if (!Pressed && IFileManager::Get().FileExists(*Permit))
		{
			if (!AimAtMonster(55) || PC->CurrentMouseCursor != EMouseCursor::Crosshairs) return true;
			Key(EKeys::LeftMouseButton, IE_Pressed);
			Key(EKeys::LeftMouseButton, IE_Released);
			for (auto Event : {IE_Pressed, IE_Repeat, IE_Released})
				Key(EKeys::Q, Event);
			UE_LOG(LogTemp, Display, TEXT("event=slash_input"));
			Pressed = true;
		}
		if (FParse::Param(FCommandLine::Get(), TEXT("ObserveWhirlwind")))
		{
			for (TActorIterator<ANiagaraActor> It(World); It; ++It)
			{
				const auto* System = It->GetNiagaraComponent()->GetAsset();
				if (!System || System->GetPathName() != TEXT("/Game/Fab/CombatQWE/NS_A_Whirlwind.NS_A_Whirlwind")) continue;
				const FVector Location = It->GetActorLocation();
				UE_LOG(LogTemp, Display, TEXT("event=spin_fx x=%.0f y=%.0f z=%.1f"), Location.X, Location.Y, Location.Z);
				const float Age = It->GetGameTimeSinceCreation();
				if (SpinShot >= 0 && SpinShot < 10 && Age >= .016f + SpinShot * .07f && !FScreenshotRequest::IsScreenshotRequested())
				{
					UE_LOG(LogTemp, Display, TEXT("event=spin_capture shot=%d age=%.3f"), SpinShot, Age);
					FScreenshotRequest::RequestScreenshot(Permit + FString::Printf(TEXT("-spin-%02d.png"), SpinShot++), false, false);
				}
			}
		}
		FString Head, Target, Observed;
		if (const auto Window = View->GetWindow())
		{
			if (auto* Gauge = FindTagged(*Window, TEXT("SelfCastGauge")))
			{
				auto* Fill = FindTagged(*Gauge, TEXT("SelfCastFill"));
				auto* Grid = FindTagged(*Window, TEXT("SkillGrid"));
				if (Fill && Grid && Grid->GetCachedGeometry().GetLocalSize().X > 0)
				{
					const auto& G = Gauge->GetCachedGeometry();
					const auto& K = Grid->GetCachedGeometry();
					UE_LOG(LogTemp, Display, TEXT("event=cast_view step=%d shown=%d passive=%d fill=%.2f gridY=%.2f gap=%.2f center=%.2f"),
						Step, Gauge->GetVisibility().IsVisible(), Gauge->GetVisibility() == EVisibility::HitTestInvisible,
						Fill->GetCachedGeometry().GetLocalSize().X, K.GetAbsolutePosition().Y,
						K.GetAbsolutePosition().Y - G.LocalToAbsolute(FVector2D(0, G.GetLocalSize().Y)).Y,
						K.LocalToAbsolute(K.GetLocalSize() * .5f).X - G.LocalToAbsolute(G.GetLocalSize() * .5f).X);
				}
			}
			Target = ReadLabel(*Window, TEXT("SlashTargetName"));
			const UMaterialInstanceDynamic* MI = nullptr;
			for (TObjectIterator<UMaterialInstanceDynamic> It; It; ++It)
			{
				UTexture* Texture = nullptr;
				if (It->GetTextureParameterValue(FMaterialParameterInfo(TEXT("Icon")), Texture) &&
					Texture)
				{
					if (Texture->GetFName() == TEXT("A_spinning_slash"))
					{
						float Ready;
						if (It->GetScalarParameterValue(FMaterialParameterInfo(TEXT("Ready")), Ready))
						{
							const int32 Quarter = FMath::FloorToInt(Ready * 4);
							if (Quarter != LastSpinReady)
							{
								UE_LOG(LogTemp, Display, TEXT("event=spin_icon step=%d quarter=%d"), Step, Quarter);
								LastSpinReady = Quarter;
							}
						}
					}
					else if (Texture->GetFName() == TEXT("S_fireball") || Texture->GetFName() == TEXT("R_fire_pillar"))
					{
						float Ready;
						if (It->GetScalarParameterValue(FMaterialParameterInfo(TEXT("Ready")), Ready))
						{
							const int32 Quarter = FMath::FloorToInt(Ready * 4);
							const bool bPillar = Texture->GetFName() == TEXT("R_fire_pillar");
							int32& LastQuarter = bPillar ? LastPillarReady : LastFireballReady;
							if (Quarter != LastQuarter)
							{
								UE_LOG(LogTemp, Display, TEXT("event=%s_icon step=%d quarter=%d"), bPillar ? TEXT("pillar") : TEXT("fireball"), Step, Quarter);
								LastQuarter = Quarter;
							}
						}
					}
					else if (Texture->GetFName() == TEXT("Q_single_slash"))
					{
						MI = *It;
					}
				}
			}
			float Fraction;
			if (MI && MI->GetScalarParameterValue(FMaterialParameterInfo(TEXT("Ready")), Fraction))
			{
				if (!Captured && Fraction >= .45f && Fraction < .6f)
				{
					CapturePanel(*Window, Permit + TEXT("-cooldown.png"));
					Captured = true;
				}
				const int32 Quarter = FMath::FloorToInt(Fraction * 4);
				if (LastReady != Quarter)
				{
					UE_LOG(LogTemp, Display, TEXT("event=slash_icon ready=%.3f"), Fraction);
					LastReady = Quarter;
				}
			}
		}
		for (TActorIterator<ANearbyMonster> It(World); It; ++It)
			if (const auto* Label = It->FindComponentByClass<UWidgetComponent>())
				if (auto Widget = Label->GetSlateWidget()) Head = ReadLabel(*Widget, TEXT("MonsterHp"));
		for (TActorIterator<AActor> It(World); It; ++It)
			if (It->GetClass()->GetFName() == TEXT("NearbyCharacter")) Observed = Pose(*It, TEXT("peer"));
		const FString Snapshot = FString::Printf(TEXT("self=%s observed=%s target=[%s] head=[%s]"), *Pose(Self, TEXT("self")), *Observed, *Target, *Head);
		if (Snapshot != Last)
		{
			UE_LOG(LogTemp, Display, TEXT("event=slash_view %s"), *Snapshot);
			Last = Snapshot;
		}
		return true;
	}));
 }));
}
#endif
