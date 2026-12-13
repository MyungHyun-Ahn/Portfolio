#include "NearbyActors.h"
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
	// 발동 이펙트의 표시 시간. Effect 표의 DisplayMs가 0일 때 쓴다. 디버그 발동 윤곽과 같은 길이다.
	constexpr double DefaultActivationSeconds = .25;

	FRotator FxYaw(FVector2D Origin, FVector2D Aim)
	{
		return FVector(Aim.X - Origin.X, Aim.Y - Origin.Y, 0).Rotation();
	}
}

FVector SkillFx::GetEffectScale(const GameLoginBridge::SEffect& Effect, const GameLoginBridge::SSkillArea* Area)
{
	FVector Scale(Effect.scaleX, Effect.scaleY, Effect.scaleZ);
	if (!Area)
	{
		return Scale;
	}
	if (Area->shape == GameLoginBridge::EAreaShape::Rectangle)
	{
		if (Effect.artLengthCm > 0)
		{
			Scale.X *= Area->length / Effect.artLengthCm;
		}
		if (Effect.artWidthCm > 0)
		{
			Scale.Y *= 2. * Area->halfWidth / Effect.artWidthCm;
		}
	}
	else if (Effect.artRadiusCm > 0)
	{
		const double Ratio = Area->radius / Effect.artRadiusCm;
		Scale.X *= Ratio;
		Scale.Y *= Ratio;
	}
	return Scale;
}

UObject* FNearbyActors::LoadSkillAsset(const char* Path)
{
	const FString Text(UTF8_TO_TCHAR(Path));
	const FSoftObjectPath Asset(Text);
	UObject* Loaded = Asset.ResolveObject();
	if (!Loaded && Asset.IsValid() && FPackageName::DoesPackageExist(Asset.GetLongPackageName()))
	{
		Loaded = Asset.TryLoad();
	}
	if (!Loaded && !ReportedMissingAssets.Contains(Text))
	{
		ReportedMissingAssets.Add(Text);
		UE_LOG(LogTemp, Warning, TEXT("event=skill_asset_missing asset=%s | 스킬 연출 에셋이 없어 표시하지 않거나 기본 표시를 씁니다."), *Text);
	}
	return Loaded;
}

bool FNearbyActors::ShowSkillEffect(uint64 Id, uint32 Skill, bool bWindup, double X, double Y, double AimX, double AimY)
{
	uint32 CastEffectId = 0, ActivateEffectId = 0, ObjectEffectId = 0;
	const char* ObjectMaterial = nullptr;
	if (!GameLoginBridge::GetSkillEffects(Skill, CastEffectId, ActivateEffectId, ObjectEffectId, ObjectMaterial))
	{
		return false;
	}
	const uint32 EffectId = bWindup ? CastEffectId : ActivateEffectId;
	if (EffectId == 0)
	{
		return false;
	}
	// 시전 예고는 시전 시간 동안 남는다.
	double Seconds = DefaultActivationSeconds;
	if (bWindup)
	{
		uint32 Name, CooldownMs, CastMs, ProjectileRadius;
		if (!GameLoginBridge::GetSkill(Skill, Name, CooldownMs, CastMs, ProjectileRadius) || CastMs == 0)
		{
			return false;
		}
		Seconds = CastMs / 1000.;
	}
	GameLoginBridge::SSkillArea Area;
	if (GameLoginBridge::GetSkillArea(Skill, X, Y, AimX, AimY, Area))
	{
		return ShowEffect(Id, Skill, EffectId, bWindup, {Area.x, Area.y}, {AimX, AimY}, &Area, Seconds);
	}
	return ShowEffect(Id, Skill, EffectId, bWindup, {X, Y}, {AimX, AimY}, nullptr, Seconds);
}

bool FNearbyActors::ShowEffect(uint64 Id, uint32 Skill, uint32 EffectId, bool bWindup, FVector2D Origin, FVector2D Aim,
	const GameLoginBridge::SSkillArea* Area, double DefaultSeconds)
{
	UWorld* Entry = World.Get();
	GameLoginBridge::SEffect Effect;
	if (!Entry || Entry->bIsTearingDown || !GameLoginBridge::GetEffect(EffectId, Effect))
	{
		return false;
	}
	// 원 범위(시전자 중심 회전 등)는 방향 없이 그린다. 그 밖에는 조준점이 기준점과 같으면 방향을 정할 수 없어 그리지 않는다.
	const bool bDirectionless = Area && Area->shape == GameLoginBridge::EAreaShape::Circle;
	if (!bDirectionless && Origin.Equals(Aim))
	{
		return false;
	}
	UObject* Asset = LoadSkillAsset(Effect.assetPath);
	if (!Asset)
	{
		return false;
	}
	const FRotator Yaw = bDirectionless ? FRotator::ZeroRotator : FxYaw(Origin, Aim);
	const FVector Location(Origin.X, Origin.Y, Effect.offsetZCm);
	const FTransform Transform(Yaw, Location, SkillFx::GetEffectScale(Effect, Area));
	const double Seconds = Effect.displayMs > 0 ? Effect.displayMs / 1000. : DefaultSeconds;
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	if (auto* System = Cast<UNiagaraSystem>(Asset))
	{
#if WITH_EDITOR
		// 쿠킹 전 첫 로드는 TryLoad가 돌아온 뒤에도 컴파일 중일 수 있다.
		if (!System->IsValid() && System->HasOutstandingCompilationRequests())
		{
			System->WaitForCompilationComplete(false, false);
		}
#endif
		if (!System->IsValid())
		{
			UE_LOG(LogTemp, Warning, TEXT("event=skill_effect_invalid effect_id=%u asset=%s | Niagara 시스템을 쓸 수 없습니다."),
				EffectId, *System->GetPathName());
			return false;
		}
		Params.CustomPreSpawnInitialization = [](AActor* Spawned)
		{
			CastChecked<ANiagaraActor>(Spawned)->GetNiagaraComponent()->SetAutoActivate(false);
		};
		auto* Actor = Entry->SpawnActor<ANiagaraActor>(ANiagaraActor::StaticClass(), Transform, Params);
		if (!Actor)
		{
			return false;
		}
		Actor->SetActorEnableCollision(false);
		auto* Component = Actor->GetNiagaraComponent();
		Component->SetAsset(System);
		if (!FMath::IsNearlyEqual(Effect.playbackRate, 1.f))
		{
			Component->SetForceSolo(true);
			Component->SetCustomTimeDilation(Effect.playbackRate);
		}
		if (Effect.beamEndParam)
		{
			// 빔 끝은 판정이 닿는 거리(직사각형 길이, 원·부채꼴 반지름, 범위가 없으면 조준점까지)만큼 조준 방향으로 간 점이다.
			// 이펙트 기준의 지역 좌표로 넘긴다.
			const double Reach = !Area ? FVector2D::Distance(Origin, Aim) :
				Area->shape == GameLoginBridge::EAreaShape::Rectangle ? Area->length : Area->radius;
			Component->SetVariableVec3(FName(UTF8_TO_TCHAR(Effect.beamEndParam)),
				Transform.InverseTransformPosition(Location + Yaw.Vector() * Reach));
		}
		Component->Activate(true);
		SkillFxActors.Add(Id, FSkillFx{Actor, Aim, Skill, bWindup, Seconds, Seconds, nullptr});
		return true;
	}

	auto* Mesh = Cast<UStaticMesh>(Asset);
	if (!Mesh)
	{
		UE_LOG(LogTemp, Warning, TEXT("event=skill_effect_invalid effect_id=%u asset=%s | Niagara 시스템이나 스태틱 메시가 아닙니다."),
			EffectId, *Asset->GetPathName());
		return false;
	}
	auto* Actor = Entry->SpawnActor<AStaticMeshActor>(Location, Yaw, Params);
	if (!Actor)
	{
		return false;
	}
	auto* Body = Actor->GetStaticMeshComponent();
	Body->SetMobility(EComponentMobility::Movable);
	Actor->SetActorEnableCollision(false);
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->SetGenerateOverlapEvents(false);
	Body->SetCanEverAffectNavigation(false);
	Body->SetCastShadow(false);
	Body->SetReceivesDecals(false);
	Body->SetStaticMesh(Mesh);
	Actor->SetActorScale3D(Transform.GetScale3D());
	auto* Material = Body->CreateDynamicMaterialInstance(0);
	if (Material)
	{
		Material->SetScalarParameterValue(TEXT("Phase"), 0.f);
	}
	SkillFxActors.Add(Id, FSkillFx{Actor, Aim, Skill, bWindup, Seconds, Seconds, Material});
	return true;
}

bool FNearbyActors::AttachObjectEffect(AStaticMeshActor& Owner, uint32 EffectId, bool bTrail, const GameLoginBridge::SSkillArea* Area)
{
	GameLoginBridge::SEffect Effect;
	if (EffectId == 0 || !GameLoginBridge::GetEffect(EffectId, Effect))
	{
		return false;
	}
	auto* System = Cast<UNiagaraSystem>(LoadSkillAsset(Effect.assetPath));
	if (!System)
	{
		return false;
	}
	auto* Flame = NewObject<UNiagaraComponent>(&Owner);
	Owner.AddInstanceComponent(Flame);
	Flame->SetAutoActivate(false);
	Flame->SetAutoDestroy(false);
	Flame->SetupAttachment(Owner.GetRootComponent());
	// 객체 메시의 크기와 이펙트 아트의 배율은 별개라 크기는 절대값으로 두고, 판정 범위가 있으면 그 크기에 맞춘다.
	// 상대 위치에는 객체 메시의 크기가 곱해지므로 높이(cm)는 그만큼 나눈다.
	// 투사체 꼬리는 구체 메시(반지름 50) 안쪽에서 진행 반대편을 향한다.
	Flame->SetAbsolute(false, false, true);
	Flame->SetRelativeLocation(FVector(bTrail ? -32. : 0., 0., Effect.offsetZCm / Owner.GetActorScale3D().Z));
	Flame->SetRelativeRotation(FRotator(0., bTrail ? 180. : 0., 0.));
	Flame->SetRelativeScale3D(SkillFx::GetEffectScale(Effect, Area));
	Flame->SetAsset(System);
	if (!FMath::IsNearlyEqual(Effect.playbackRate, 1.f))
	{
		Flame->SetForceSolo(true);
		Flame->SetCustomTimeDilation(Effect.playbackRate);
	}
	Flame->RegisterComponent();
	Flame->Activate(true);
	return true;
}

void FNearbyActors::CorrectSkillFx(uint64 Id, uint32 Skill, FVector2D Origin)
{
	for (auto It = SkillFxActors.CreateKeyIterator(Id); It; ++It)
	{
		const auto& Fx = It.Value();
		if (!Fx.bWindup || Fx.Skill != Skill)
		{
			continue;
		}
		// ShowEffect와 같은 규칙으로 놓는다. 판정 범위가 있으면 그 기준점이고, 원은 방향이 없다.
		GameLoginBridge::SSkillArea Area;
		const bool bArea = GameLoginBridge::GetSkillArea(Skill, Origin.X, Origin.Y, Fx.Aim.X, Fx.Aim.Y, Area);
		const bool bDirectionless = bArea && Area.shape == GameLoginBridge::EAreaShape::Circle;
		const FVector2D Anchor = bArea ? FVector2D(Area.x, Area.y) : Origin;
		if (!bDirectionless && Anchor.Equals(Fx.Aim))
		{
			if (auto* Actor = Fx.Actor.Get())
			{
				Actor->Destroy();
			}
			It.RemoveCurrent();
		}
		else if (auto* Actor = Fx.Actor.Get())
		{
			Actor->SetActorLocationAndRotation(FVector(Anchor, Actor->GetActorLocation().Z),
				bDirectionless ? FRotator::ZeroRotator : FxYaw(Anchor, Fx.Aim));
		}
		return;
	}
}

void FNearbyActors::RemoveSkillFx(uint64 Id, bool bWindupOnly)
{
	for (auto It = SkillFxActors.CreateKeyIterator(Id); It; ++It)
	{
		if (bWindupOnly && !It.Value().bWindup) continue;
		if (World.IsValid() && !World->bIsTearingDown)
		{
			if (auto* Actor = It.Value().Actor.Get()) Actor->Destroy();
		}
		It.RemoveCurrent();
	}
}
