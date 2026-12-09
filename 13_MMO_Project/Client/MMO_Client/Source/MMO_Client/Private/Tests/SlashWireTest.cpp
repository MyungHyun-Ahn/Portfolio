#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING
#include "Animation/AnimSingleNodeInstance.h"
#include "Animation/AnimationAsset.h"
#include "Components/SkeletalMeshComponent.h"
#include "Camera/CameraComponent.h"
#include "Components/WidgetComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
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
		UE_LOG(LogTemp, Display, TEXT("event=slash_hand role=%s time=%.3f hand=%.2f:%.2f:%.2f"), Role, Node->GetCurrentTime(), Hand.X, Hand.Y, Hand.Z);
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
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(GI, [GI, Permit, Pressed = false, Last = FString(), Step = 0, LastReady = -1, Captured = false, SpinShot = -1, SavedMaxDelta = 0.f, LastSpinReady = -1](float) mutable
	{
		auto* World = GI->GetWorld();
		auto* PC = World ? GI->GetFirstLocalPlayerController(World) : nullptr;
		auto* Self = PC ? Cast<AMMOSelfCharacter>(PC->GetPawn()) : nullptr;
		auto* View = GI->GetGameViewportClient();
		if (!Self || PC->IsMoveInputIgnored() || !View || !View->Viewport) return true;
		auto Key = [&](FKey K, EInputEvent E)
		{
			PC->InputKey(FInputKeyEventArgs(View->Viewport, INPUTDEVICEID_NONE, K, E, FPlatformTime::Cycles64()));
		};
		if (!Step)
		{
			FVector Eye;
			FRotator Rotation;
			PC->GetPlayerViewPoint(Eye, Rotation);
			const FVector Ray = Rotation.Vector();
			if (Ray.Z < -.01)
			{
				const FVector Point = Eye + Ray * ((20. - Eye.Z) / Ray.Z);
				UE_LOG(LogTemp, Display, TEXT("event=slash_ray x=%d y=%d"), FMath::RoundToInt(Point.X), FMath::RoundToInt(Point.Y));
				Step = 1;
			}
		}
		if (Step > 0)
		{
			FString Cmd;
			const FString File = Permit + FString::FromInt(Step);
			if (IFileManager::Get().FileExists(*File) && FFileHelper::LoadFileToString(Cmd, *File))
			{
				if (Cmd == TEXT("cursor")) { Key(EKeys::LeftControl, IE_Pressed); Key(EKeys::LeftControl, IE_Released); }
				else if (Cmd == TEXT("far") || Cmd == TEXT("near"))
				{
					for (TActorIterator<ANearbyMonster> It(World); It; ++It)
						if (It->GetEntityId() == (Cmd == TEXT("far") ? 88 : 99))
						{
							FVector2D Pixel;
							if (PC->ProjectWorldLocationToScreen(It->FindComponentByClass<UBoxComponent>()->Bounds.Origin, Pixel))
								PC->SetMouseLocation(FMath::RoundToInt(Pixel.X), FMath::RoundToInt(Pixel.Y));
						}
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
				else if (Cmd == TEXT("rmb")) { Key(EKeys::RightMouseButton, IE_Pressed); Key(EKeys::RightMouseButton, IE_Released); }
				else if (Cmd == TEXT("q")) { Key(EKeys::Q, IE_Pressed); Key(EKeys::Q, IE_Released); }
				else if (Cmd == TEXT("w") || Cmd == TEXT("e"))
				{
					FHitResult Ground;
					bool bHit;
					if (Cmd == TEXT("w"))
					{
						const TArray<TEnumAsByte<EObjectTypeQuery>> Objects{UEngineTypes::ConvertToObjectType(ECC_WorldStatic)};
						bHit = PC->GetHitResultUnderCursorForObjects(Objects, false, Ground);
					}
					else
					{
						FVector Eye;
						FRotator ViewRotation;
						PC->GetPlayerViewPoint(Eye, ViewRotation);
						bHit = World->LineTraceSingleByObjectType(Ground, Eye, Eye + ViewRotation.Vector() * HALF_WORLD_MAX,
							FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams(NAME_None, false, Self));
					}
					if (bHit)
					{
						UE_LOG(LogTemp, Display, TEXT("event=skill_ground step=%d x=%d y=%d"), Step,
							FMath::RoundToInt(Ground.ImpactPoint.X), FMath::RoundToInt(Ground.ImpactPoint.Y));
					}
					const FKey SkillKey = Cmd == TEXT("w") ? EKeys::W : EKeys::E;
					for (auto Event : {IE_Pressed, IE_Repeat, IE_Released})
					{
						Key(SkillKey, Event);
					}
				}
				else if (Cmd == TEXT("sky"))
				{
					auto* Camera = Self->FindComponentByClass<UCameraComponent>();
					if (!Camera)
					{
						UE_LOG(LogTemp, Error, TEXT("event=slash_command_failed step=%d cmd=sky reason=missing_camera | 카메라가 없습니다."), Step);
						FPlatformMisc::RequestExitWithStatus(false, 1);
						return false;
					}
					Camera->SetWorldRotation(FRotator(90, 0, 0));
				}
				else if (Cmd == TEXT("hold")) Key(EKeys::LeftMouseButton, IE_Pressed);
				else if (Cmd == TEXT("release")) Key(EKeys::LeftMouseButton, IE_Released);
				else if (Cmd == TEXT("a") || Cmd == TEXT("repeat") || Cmd == TEXT("sky_a"))
				{
					if (Cmd == TEXT("sky_a"))
					{
						FVector Eye;
						FRotator ViewRotation;
						PC->GetPlayerViewPoint(Eye, ViewRotation);
						FHitResult Ground;
						const bool bHit = World->LineTraceSingleByObjectType(Ground, Eye, Eye + ViewRotation.Vector() * HALF_WORLD_MAX,
							FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams(NAME_None, false, Self));
						UE_LOG(LogTemp, Display, TEXT("event=spin_ground step=%d hit=%d"), Step, bHit);
					}
					if (Cmd != TEXT("repeat"))
					{
						Key(EKeys::A, IE_Pressed);
					}
					Key(EKeys::A, IE_Repeat);
					Key(EKeys::A, IE_Released);
				}
				else if (Cmd == TEXT("disabled"))
					for (auto K : {EKeys::R,EKeys::S,EKeys::D,EKeys::F})
					{ Key(K, IE_Pressed); Key(K, IE_Released); }
				UE_LOG(LogTemp, Display, TEXT("event=slash_command step=%d cmd=%s"), Step, *Cmd);
				++Step;
			}
		}
		if (!Pressed && IFileManager::Get().FileExists(*Permit))
		{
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
