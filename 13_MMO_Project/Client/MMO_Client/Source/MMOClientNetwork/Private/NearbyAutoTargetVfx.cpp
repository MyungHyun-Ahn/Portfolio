#include "NearbyActors.h"
#include "SkillBarRecipe.h"
#include "SkillFxSettings.h"
#include "NiagaraActor.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Misc/PackageName.h"

namespace
{
	constexpr uint32 Sweep = MMOSkillBar::Sweep.SkillId;
	constexpr uint32 Pierce = MMOSkillBar::Pierce.SkillId;
	constexpr uint32 Whirlwind = MMOSkillBar::Whirlwind.SkillId;

	UStaticMesh* LoadFxMesh(const TCHAR* Name)
	{
		const FString Package = FString(TEXT("/Game/VFX/AutoTarget/")) + Name;
		if (!FPackageName::DoesPackageExist(Package)) return nullptr;
		return LoadObject<UStaticMesh>(nullptr, *(Package + TEXT(".") + Name));
	}

	FRotator FxYaw(FVector2D Origin, FVector2D Aim)
	{
		return FVector(Aim.X - Origin.X, Aim.Y - Origin.Y, 0).Rotation();
	}
}

const FSkillFxSelection* USkillFxSettings::FindSelection(uint32 Skill) const
{
	switch (Skill)
	{
	case MMOSkillBar::Slash.SkillId: return &Q;
	case Sweep: return &W;
	case Pierce: return &E;
	case Whirlwind: return &A;
	default: return nullptr;
	}
}

bool AutoTargetVfx::GetActivationScale(uint32 Skill, const GameLoginBridge::SSkillArea& Area, FVector& OutScale)
{
	// 분모는 게임 수치가 아니라 AutoTargetVfx.manifest.json의 원본 메시 치수다.
	using GameLoginBridge::EAreaShape;
	if (Skill == Sweep && Area.shape == EAreaShape::Cone && Area.radius > 0 &&
		FMath::IsNearlyEqual(Area.halfAngleRadians, UE_DOUBLE_PI / 3., 1.e-6))
	{
		OutScale = FVector(Area.radius / 350., Area.radius / 350., 1.);
		return true;
	}
	if (Skill == Pierce && Area.shape == EAreaShape::Rectangle && Area.length > 0 && Area.halfWidth > 0)
	{
		OutScale = FVector(Area.length / 600., 2. * Area.halfWidth / 150., 1.);
		return true;
	}
	return false;
}

bool FNearbyActors::ShowSelectedFx(uint64 Id, uint32 Skill, FVector2D Origin, FVector2D Aim, FVector Scale, double Reach, double Duration)
{
	const auto* Slot = GetDefault<USkillFxSettings>()->FindSelection(Skill);
	if (!Slot || !World.IsValid() || World->bIsTearingDown || (Skill != Whirlwind && Origin.Equals(Aim)))
	{
		return false;
	}
	const auto& Selection = *Slot;
	auto ReportAssetFailure = [&](const TCHAR* Reason)
	{
		if (Skill == Whirlwind && !ReportedWhirlwindAssets.Contains(Selection.System))
		{
			ReportedWhirlwindAssets.Add(Selection.System);
			UE_LOG(LogTemp, Warning, TEXT("event=selected_fx_failed reason=%s skill=%u asset=%s | 회전 베기 에셋을 사용할 수 없습니다."),
				Reason, Skill, *Selection.System.ToString());
		}
	};
	auto* System = Cast<UNiagaraSystem>(Selection.System.ResolveObject());
	if (!System)
	{
		if (Selection.System.IsNull() || !FPackageName::DoesPackageExist(Selection.System.GetLongPackageName()))
		{
			ReportAssetFailure(TEXT("asset_missing"));
			return false;
		}
		System = Cast<UNiagaraSystem>(Selection.System.TryLoad());
	}
#if WITH_EDITOR
	// An uncooked first load can still be compiling when TryLoad returns.
	if (System && !System->IsValid() && System->HasOutstandingCompilationRequests())
	{
		UE_LOG(LogTemp, Display, TEXT("Selected FX %s: waiting for first-load compilation"), *System->GetPathName());
		System->WaitForCompilationComplete(false, false);
	}
#endif
	if (!System || !System->IsValid())
	{
		ReportAssetFailure(TEXT("asset_load_failed"));
		return false;
	}
	const FRotator Yaw = Skill == Whirlwind ? FRotator::ZeroRotator : FxYaw(Origin, Aim);
	const FVector Location = FVector(Origin, 0) + Yaw.RotateVector(Selection.Offset);
	const FTransform Transform(Yaw.Quaternion() * Selection.Rotation.Quaternion(), Location, Scale * Selection.Scale);
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Params.CustomPreSpawnInitialization = [](AActor* Spawned)
	{
		CastChecked<ANiagaraActor>(Spawned)->GetNiagaraComponent()->SetAutoActivate(false);
	};
	auto* Actor = World->SpawnActor<ANiagaraActor>(ANiagaraActor::StaticClass(), Transform, Params);
	if (!Actor)
	{
		if (Skill == Whirlwind && !World->bIsTearingDown)
		{
			UE_LOG(LogTemp, Warning, TEXT("event=selected_fx_failed reason=spawn_failed skill=%u | 회전 베기 액터를 생성할 수 없습니다."), Skill);
		}
		return false;
	}
	Actor->SetActorEnableCollision(false);
	auto* Component = Actor->GetNiagaraComponent();
	Component->SetAsset(System);
	if (Selection.PlaybackRate > 0.f && !FMath::IsNearlyEqual(Selection.PlaybackRate, 1.f))
	{
		Component->SetForceSolo(true);
		Component->SetCustomTimeDilation(Selection.PlaybackRate);
	}
	for (const auto& Param : Selection.Floats)
	{
		Component->SetVariableFloat(Param.Key, Param.Value);
	}
	for (const auto& Param : Selection.Colors)
	{
		Component->SetVariableLinearColor(Param.Key, Param.Value);
	}
	for (const auto& Param : Selection.Vectors)
	{
		Component->SetVariableVec3(Param.Key, Param.Value);
	}
	if (!Selection.EndPosition.IsNone())
	{
		Component->SetVariablePosition(Selection.EndPosition, Location + Yaw.Vector() * Reach);
	}
	if (!Selection.LocalBeamEnd.IsNone())
	{
		Component->SetVariableVec3(Selection.LocalBeamEnd, Transform.InverseTransformPosition(Location + Yaw.Vector() * Reach));
	}
	Component->Activate(true);
	if (Selection.DisplaySeconds > 0.f)
	{
		Duration = Selection.DisplaySeconds;
	}
	AutoTargetFx.Add(Id, FAutoTargetFx{Actor, Aim, Skill, false, Duration, Duration, nullptr});
	return true;
}

void FNearbyActors::ShowAutoTargetFx(uint64 Id, uint32 Skill, bool bWindup, FVector2D Aim, const GameLoginBridge::SSkillArea& Area)
{
	if (!World.IsValid() || World->bIsTearingDown) return;
	if (Skill == Whirlwind && !bWindup)
	{
		const auto* Settings = GetDefault<USkillFxSettings>();
		const double ArtRadius = Settings->WhirlwindArtRadiusCm;
		const double Duration = Settings->A.DisplaySeconds;
		if (Area.shape != GameLoginBridge::EAreaShape::Circle || !FMath::IsFinite(Area.radius) || Area.radius <= 0 ||
			!FMath::IsFinite(ArtRadius) || ArtRadius <= 0 || !FMath::IsFinite(Duration) || Duration <= 0)
		{
			UE_LOG(LogTemp, Warning, TEXT("event=selected_fx_invalid skill=%u shape=%d radius=%g artRadius=%g duration=%g | 회전 베기 표시 데이터가 잘못되었습니다."),
				Skill, static_cast<int32>(Area.shape), Area.radius, ArtRadius, Duration);
			return;
		}
		const double XY = Area.radius / ArtRadius;
		ShowSelectedFx(Id, Skill, {Area.x, Area.y}, Aim, FVector(XY, XY, 1), Area.radius, Duration);
		return;
	}
	if (Skill != Pierce && (Skill != Sweep || bWindup)) return;
	const FVector2D Origin(Area.x, Area.y);
	if (Origin.Equals(Aim)) return;
	FVector Scale = FVector::OneVector;
	// 발동 잔상의 길이는 아트 재생 시간이고 예고의 길이만 시전 데이터에서 읽는다.
	double Duration = Skill == Sweep ? .26 : .22;
	if (bWindup)
	{
		uint32 Name, CooldownMs, CastMs, ProjectileRadius;
		if (!GameLoginBridge::GetSkill(Skill, Name, CooldownMs, CastMs, ProjectileRadius) || CastMs == 0) return;
		Duration = CastMs / 1000.;
	}
	else if (!AutoTargetVfx::GetActivationScale(Skill, Area, Scale))
	{
		UE_LOG(LogTemp, Warning, TEXT("event=auto_target_fx_shape_mismatch skill=%u | 메시가 판정 모양을 표현할 수 없습니다."), Skill);
		return;
	}
	if (!bWindup)
	{
		const auto* Settings = GetDefault<USkillFxSettings>();
		const bool bSelected = ShowSelectedFx(Id, Skill, Origin, Aim, Scale, Skill == Sweep ? Area.radius : Area.length, Duration);
		const float DisplaySeconds = Skill == Sweep ? Settings->W.DisplaySeconds : (bSelected ? Settings->E.DisplaySeconds : 0.f);
		if (DisplaySeconds > 0.f)
		{
			Duration = DisplaySeconds;
		}
	}
	// 밝은 바닥에서도 검날과 번개 줄기가 남도록 발동 메시와 입자를 함께 표시한다.
	const TCHAR* Name = bWindup ? TEXT("SM_PierceCast") : (Skill == Sweep ? TEXT("SM_Sweep") : TEXT("SM_Pierce"));
	UStaticMesh* Mesh = LoadFxMesh(Name);
	if (!Mesh)
	{
		UE_LOG(LogTemp, Warning, TEXT("event=auto_target_fx_missing skill=%u | 스킬 표시 메시가 없습니다."), Skill);
		return;
	}
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* Actor = World->SpawnActor<AStaticMeshActor>(FVector(Origin, 0), FxYaw(Origin, Aim), Params);
	if (!Actor) return;
	auto* Body = Actor->GetStaticMeshComponent();
	Body->SetMobility(EComponentMobility::Movable);
	Actor->SetActorEnableCollision(false);
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->SetGenerateOverlapEvents(false);
	Body->SetCanEverAffectNavigation(false);
	Body->SetCastShadow(false);
	Body->SetReceivesDecals(false);
	Body->SetStaticMesh(Mesh);
	Actor->SetActorScale3D(Scale);
	auto* Material = Body->CreateDynamicMaterialInstance(0);
	if (Material)
	{
		Material->SetScalarParameterValue(TEXT("Phase"), 0.f);
	}
	AutoTargetFx.Add(Id, FAutoTargetFx{Actor, Aim, Skill, bWindup, Duration, Duration, Material});
}

void FNearbyActors::CorrectAutoTargetFx(uint64 Id, uint32 Skill, FVector2D Origin)
{
	for (auto It = AutoTargetFx.CreateKeyIterator(Id); It; ++It)
	{
		const auto& Fx = It.Value();
		if (!Fx.bWindup || Fx.Skill != Skill) continue;
		if (Origin.Equals(Fx.Aim))
		{
			if (auto* Actor = Fx.Actor.Get()) Actor->Destroy();
			It.RemoveCurrent();
		}
		else if (auto* Actor = Fx.Actor.Get())
		{
			Actor->SetActorLocationAndRotation(FVector(Origin, 0), FxYaw(Origin, Fx.Aim));
		}
		return;
	}
}

void FNearbyActors::RemoveAutoTargetFx(uint64 Id, bool bWindupOnly)
{
	for (auto It = AutoTargetFx.CreateKeyIterator(Id); It; ++It)
	{
		if (bWindupOnly && !It.Value().bWindup) continue;
		if (World.IsValid() && !World->bIsTearingDown)
		{
			if (auto* Actor = It.Value().Actor.Get()) Actor->Destroy();
		}
		It.RemoveCurrent();
	}
}
