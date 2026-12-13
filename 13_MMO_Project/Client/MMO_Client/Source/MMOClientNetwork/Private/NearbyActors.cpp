#include "NearbyActors.h"
#include "SkillBarRecipe.h"
#include "SlashAnimation.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "GameLoginSubsystem.h"
#include "Engine/GameInstance.h"
#include "GameFramework/PlayerController.h"
#include "NearbyCharacter.h"
#include "Components/LineBatchComponent.h"
#include "NearbyMonster.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "Misc/PackageName.h"
#include "SkillFxSettings.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"

namespace
{
AStaticMeshActor* SpawnSkillActor(UWorld& World)
{
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	return World.SpawnActor<AStaticMeshActor>(FVector::ZeroVector, FRotator::ZeroRotator, Params);
}

void AttachProjectileFire(AStaticMeshActor& Owner, uint64 Id)
{
	const auto* Settings = GetDefault<USkillFxSettings>();
	const auto& Path = Settings->ActorFireSystem;
	auto* System = Path.IsValid() && FPackageName::DoesPackageExist(Path.GetLongPackageName()) ? Cast<UNiagaraSystem>(Path.TryLoad()) : nullptr;
	if (System)
	{
		auto* Flame = NewObject<UNiagaraComponent>(&Owner);
		Owner.AddInstanceComponent(Flame);
		Flame->SetAutoActivate(false);
		Flame->SetAutoDestroy(false);
		Flame->SetupAttachment(Owner.GetRootComponent());
		// 투사체 메시의 반경과 화염 아트의 배율은 별개다.
		Flame->SetAbsolute(false, false, true);
		Flame->SetRelativeLocation(FVector(-32., 0., 0.));
		Flame->SetRelativeRotation(FRotator(0., 180., 0.));
		Flame->SetRelativeScale3D(FVector(Settings->ProjectileFireScale));
		Flame->SetAsset(System);
		Flame->RegisterComponent();
		Flame->Activate(true);
	}
	const auto& CorePath = Settings->ProjectileCoreMaterial;
	auto* Core = CorePath.IsValid() && FPackageName::DoesPackageExist(CorePath.GetLongPackageName())
		? Cast<UMaterialInterface>(CorePath.TryLoad()) : nullptr;
	if (Core)
	{
		Owner.GetStaticMeshComponent()->SetMaterial(0, Core);
	}
	UE_LOG(LogTemp, Log, TEXT("event=actor_fire_spawn role=S id=%llu niagara=%d core=%d | 서버 오브젝트 표시를 생성했습니다."),
		Id, System != nullptr, Core != nullptr);
}
}

void FNearbyActors::SkillRejected(uint32 Skill, uint32 MessageId)
{
	const char* Message = nullptr;
	if (!GameLoginBridge::GetText(MessageId, Message)) return;
	UE_LOG(LogTemp, Display, TEXT("event=skill_rejected skill=%u message=%u | %s"), Skill, MessageId, UTF8_TO_TCHAR(Message));
	if (UWorld* Entry = World.Get())
	{
		if (APlayerController* Controller = Entry->GetFirstPlayerController()) Controller->ClientMessage(UTF8_TO_TCHAR(Message));
	}
}

void FNearbyActors::Spawn(uint64 Id, int32 X, int32 Y, const wchar_t* Nickname)
{
	check(IsInGameThread());
	UWorld* Entry = World.Get();
	if (!Entry || Entry->bIsTearingDown) return;
	const FVector Position(X, Y, 0); // Lvl_FlatTest의 평지, 서버 XY는 cm다.
	ANearbyCharacter* Actor = Actors.FindRef(Id).Get();
	if (!Actor)
	{
		Actor = Entry->SpawnActor<ANearbyCharacter>(Position, FRotator::ZeroRotator);
		if (!Actor)
		{
			UE_LOG(LogTemp, Warning, TEXT("event=nearby_spawn_failed id=%llu | 주변 캐릭터를 표시하지 못했습니다."), Id);
			return;
		}
		Actors.Add(Id, Actor);
	}
	else Actor->ResetMovement(Position);
	Actor->SetNickname(Nickname);
}

void FNearbyActors::SpawnMonster(uint64 Id, int32 X, int32 Y, uint32 MonsterId, uint32 Hp, uint32 MaxHp)
{
	check(IsInGameThread());
	UWorld* Entry = World.Get();
	if (!Entry || Entry->bIsTearingDown) return;
	unsigned int NameStringId = 0;
	unsigned int ScalePercent = 0;
	const char* pMeshAssetPath = nullptr;
	if (!GameLoginBridge::GetMonster(MonsterId, NameStringId, pMeshAssetPath, ScalePercent))
	{
		UE_LOG(LogTemp, Warning, TEXT("event=nearby_monster_unknown id=%llu monster_id=%u | Monster 표에 없는 몬스터입니다."), Id, MonsterId);
		return;
	}

	// 메시는 표의 패키지 경로로 찾는다. 경로를 적었는데 에셋이 없으면(git에서 뺀 외부 에셋 등) 임시 도형으로 표시한다.
	USkeletalMesh* Mesh = nullptr;
	if (pMeshAssetPath)
	{
		const FString Package(UTF8_TO_TCHAR(pMeshAssetPath));
		if (FPackageName::DoesPackageExist(Package))
		{
			Mesh = LoadObject<USkeletalMesh>(nullptr, *(Package + TEXT(".") + FPackageName::GetShortName(Package)));
		}
		if (!Mesh && !MissingMeshMonsterIds.Contains(MonsterId))
		{
			MissingMeshMonsterIds.Add(MonsterId);
			UE_LOG(LogTemp, Warning, TEXT("event=monster_mesh_missing monster_id=%u package=%s | 몬스터 메시가 없어 임시 도형으로 표시합니다."),
				MonsterId, *Package);
		}
	}

	const FVector Position(X, Y, 0); // 평지, 서버 XY는 cm다.
	ANearbyMonster* Actor = Monsters.FindRef(Id).Get();
	if (!Actor)
	{
		Actor = Entry->SpawnActor<ANearbyMonster>(Position, FRotator::ZeroRotator);
		if (!Actor)
		{
			UE_LOG(LogTemp, Warning, TEXT("event=nearby_spawn_failed id=%llu | 주변 몬스터를 표시하지 못했습니다."), Id);
			return;
		}
		Monsters.Add(Id, Actor);
	}
	else Actor->SetActorLocation(Position);
	const char* pName = nullptr;
	const FText Name = GameLoginBridge::GetText(NameStringId, pName) ? FText::FromString(UTF8_TO_TCHAR(pName)) :
		FText::FromString(FString::Printf(TEXT("#%u"), NameStringId));
	Actor->SetAppearance(Id, Mesh, ScalePercent / 100.f, Name, Hp, MaxHp);
	UE_LOG(LogTemp, Log,
		TEXT("event=nearby_monster_spawned id=%llu monster_id=%u x_cm=%d y_cm=%d mesh=%d scale_percent=%u | 주변 몬스터를 표시했습니다."),
		Id, MonsterId, X, Y, Mesh ? 1 : 0, ScalePercent);
}

void FNearbyActors::SpawnAreaEffect(uint64 Id, uint32 SkillId, const GameLoginBridge::SSkillArea& Area)
{
	check(IsInGameThread());
	UWorld* Entry = World.Get();
	if (!Entry || Entry->bIsTearingDown || SkillId != MMOSkillBar::Pillar.SkillId || Area.shape != GameLoginBridge::EAreaShape::Circle || Area.radius <= 0)
	{
		return;
	}
	auto* Actor = AreaEffects.FindRef(Id).Get();
	if (!Actor)
	{
		const auto& Path = GetDefault<USkillFxSettings>()->PillarGroundMaterial;
		auto* Surface = Path.IsValid() && FPackageName::DoesPackageExist(Path.GetLongPackageName()) ? Cast<UMaterialInterface>(Path.TryLoad()) : nullptr;
		auto* Shape = LoadObject<UStaticMesh>(nullptr, Surface ? TEXT("/Engine/BasicShapes/Plane.Plane") : TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
		if (!Shape) return;
		auto* Footprint = SpawnSkillActor(*Entry);
		if (!Footprint) return;
		Footprint->SetMobility(EComponentMobility::Movable);
		Footprint->SetActorEnableCollision(false);
		auto* Mesh = Footprint->GetStaticMeshComponent();
		Mesh->SetStaticMesh(Shape);
		Mesh->SetCastShadow(false);
		Mesh->SetReceivesDecals(false);
		if (Surface) Mesh->SetMaterial(0, Surface);
		else if (auto* Fallback = Mesh->CreateDynamicMaterialInstance(0))
		{
			Fallback->SetVectorParameterValue(TEXT("Color"), FLinearColor(.055f, .046f, .05f));
		}
		Footprint->Tags.Add(TEXT("SkillAreaEffect"));
		AreaEffects.Add(Id, Footprint);
		Actor = Footprint;
		UE_LOG(LogTemp, Log, TEXT("event=actor_fire_spawn role=R id=%llu ground=%d | 서버 장판 표시를 생성했습니다."), Id, Surface != nullptr);
	}
	const auto Extent = CastChecked<AStaticMeshActor>(Actor)->GetStaticMeshComponent()->GetStaticMesh()->GetBounds().BoxExtent;
	Actor->SetActorScale3D(FVector(Area.radius / Extent.X, Area.radius / Extent.Y, 1. / FMath::Max(1., Extent.Z)));
	Actor->SetActorLocation(FVector(Area.x, Area.y, 2.));
}

void FNearbyActors::SpawnProjectile(uint64 Id, int32 X, int32 Y, uint64, uint32 Skill)
{
	check(IsInGameThread());
	UWorld* Entry = World.Get();
	uint32 Name, CooldownMs, CastMs, Radius;
	if (!Entry || Entry->bIsTearingDown || !GameLoginBridge::GetSkill(Skill, Name, CooldownMs, CastMs, Radius) || !Radius) return;

	auto* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (!Sphere) return;
	auto* Actor = Cast<AStaticMeshActor>(Projectiles.FindRef(Id).Get());
	const bool bNew = !Actor;
	if (!Actor)
	{
		Actor = SpawnSkillActor(*Entry);
		if (!Actor) return;
		Actor->SetMobility(EComponentMobility::Movable);
		Actor->SetActorEnableCollision(false);
		Actor->GetStaticMeshComponent()->SetStaticMesh(Sphere);
		if (auto* Material = Actor->GetStaticMeshComponent()->CreateDynamicMaterialInstance(0))
		{
			Material->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.f, .16f, .015f));
		}
		Actor->Tags.Add(TEXT("SkillProjectile"));
		Projectiles.Add(Id, Actor);
	}
	Actor->SetActorScale3D(FVector(Radius / Sphere->GetBounds().BoxExtent.X));
	Actor->SetActorLocation(FVector(X, Y, Radius));
	if (bNew)
	{
		AttachProjectileFire(*Actor, Id);
	}
}

ANearbyMonster* FNearbyActors::FindMonster(uint64 Id) const
{
	return Monsters.FindRef(Id).Get();
}

void FNearbyActors::SkillHit(uint64, uint32, uint64 Target, uint32 Damage, uint32 Hp)
{
	if (auto* Monster = FindMonster(Target)) Monster->ApplyHit(Damage, Hp);
}

void FNearbyActors::Move(uint64 Id, double X, double Y, bool bCorrection, double VX, double VY)
{
	check(IsInGameThread());
	UWorld* Entry = World.Get();
	if (!Entry || Entry->bIsTearingDown) return;
	if (auto* Projectile = Projectiles.FindRef(Id).Get())
	{
		Projectile->SetActorLocation(FVector(X, Y, Projectile->GetActorLocation().Z));
		if (VX != 0. || VY != 0.) Projectile->SetActorRotation(FVector(VX, VY, 0.).Rotation());
	}
	if (auto* Actor = Actors.FindRef(Id).Get()) Actor->ApplyMovement(X, Y, bCorrection, VX, VY);
}

void FNearbyActors::SkillCastStarted(uint64 Id, uint32 Skill, double X, double Y, double AimX, double AimY)
{
	RemoveAutoTargetFx(Id, true);
	GameLoginBridge::SSkillArea Area;
	if (GameLoginBridge::GetSkillArea(Skill, X, Y, AimX, AimY, Area))
	{
		Casts.Add(Id, FCastOutline{Skill, {AimX, AimY}, Area});
		ShowAutoTargetFx(Id, Skill, true, {AimX, AimY}, Area);
	}
	else Casts.Remove(Id);
}

void FNearbyActors::SkillCastOriginChanged(uint64 Id, uint32 Skill, double X, double Y)
{
	const auto* Cast = Casts.Find(Id);
	CorrectAutoTargetFx(Id, Skill, {X, Y});
	if (Cast && Cast->Skill == Skill)
	{
		GameLoginBridge::SSkillArea Area;
		if (GameLoginBridge::GetSkillArea(Skill, X, Y, Cast->Aim.X, Cast->Aim.Y, Area)) Casts[Id].Area = Area;
		else Casts.Remove(Id);
	}
}

void FNearbyActors::SkillActivated(uint64 Id, uint32 Skill, double X, double Y, double AimX, double AimY)
{
	if (Skill == MMOSkillBar::Slash.SkillId && World.IsValid())
	{
		AActor* Caster = Actors.FindRef(Id).Get();
		auto* GI = World->GetGameInstance();
		auto* Login = GI ? GI->GetSubsystem<UGameLoginSubsystem>() : nullptr;
		uint64 SelfId;
		int32 SelfX, SelfY;
		if (Login && Login->GetSelfSpawn(World.Get(), SelfId, SelfX, SelfY) && SelfId == Id)
			if (auto* PC = GI->GetFirstLocalPlayerController(World.Get())) Caster = PC->GetPawn();
		const FVector Direction = FVector(AimX - X, AimY - Y, 0).GetSafeNormal();
		if (Caster)
			if (auto* Animation = Caster->FindComponentByClass<USlashAnimation>()) Animation->Play(Direction);
		const bool bSelected = ShowSelectedFx(Id, Skill, {X, Y}, {AimX, AimY}, FVector::OneVector, FVector2D(AimX - X, AimY - Y).Size(), .14);
		if (auto* Lines = bSelected ? nullptr : World->GetLineBatcher(UWorld::ELineBatcherType::WorldPersistent))
		{
			const FVector Side(-Direction.Y, Direction.X, 0);
			const FVector Start(X, Y, 90);
			FVector Previous = Start + Direction * 55 - Side * 65 + FVector(0, 0, 30);
			for (int32 I = 1; I <= 8; ++I)
			{
				const float T = I / 8.f;
				const FVector Next = Start + Direction * (55 + 50 * FMath::Sin(PI * T))
					+ Side * (130 * T - 65) + FVector(0, 0, 30 - 60 * T);
				Lines->DrawLine(Previous, Next, FLinearColor(1.f,.82f,.52f), SDPG_World, 2.5f, .14f);
				Previous = Next;
			}
		}
	}
	const auto* Cast = Casts.Find(Id);
	if (Cast && Cast->Skill == Skill)
	{
		RemoveAutoTargetFx(Id, true);
		Casts.Remove(Id);
	}
	GameLoginBridge::SSkillArea Area;
	if (GameLoginBridge::GetSkillArea(Skill, X, Y, AimX, AimY, Area))
	{
		Activations.Add(FActivationOutline{Id, Area, 0.25});
		ShowAutoTargetFx(Id, Skill, false, {AimX, AimY}, Area);
	}
}

void FNearbyActors::StepSkillFlashes(double Seconds)
{
	for (auto It = AutoTargetFx.CreateIterator(); It; ++It)
	{
		auto& Fx = It.Value();
		Fx.SecondsLeft -= Seconds;
		if (Fx.SecondsLeft <= 0 || !Fx.Actor.IsValid())
		{
			if (auto* Actor = Fx.Actor.Get()) Actor->Destroy();
			It.RemoveCurrent();
			continue;
		}
		if (auto* Material = Fx.Material.Get())
		{
			Material->SetScalarParameterValue(TEXT("Phase"), FMath::Clamp(1.0 - Fx.SecondsLeft / Fx.Duration, 0.0, 1.0));
		}
	}
	for (auto& Flash : Activations) Flash.Remaining -= Seconds;
	Activations.RemoveAll([](const auto& Flash) { return Flash.Remaining <= 0; });
}

void FNearbyActors::DrawSkillAreas(ULineBatchComponent& Lines, double FloorZ) const
{
	auto Outline = [&](const GameLoginBridge::SSkillArea& Area)
	{
		using GameLoginBridge::EAreaShape;
		const FVector O(Area.x, Area.y, FloorZ), D(Area.dx, Area.dy, 0), Side(-Area.dy, Area.dx, 0);
		auto Edge = [&](FVector A, FVector B) { Lines.DrawLine(A, B, FLinearColor::Red, SDPG_World, 2.f, -1.f); };
		if (Area.shape == EAreaShape::Rectangle)
		{
			const FVector A = O - Side * Area.halfWidth, B = O + Side * Area.halfWidth, Length = D * Area.length;
			Edge(A, B); Edge(B, B + Length); Edge(B + Length, A + Length); Edge(A + Length, A);
			return;
		}
		const bool bCone = Area.shape == EAreaShape::Cone;
		const double Heading = bCone ? FMath::Atan2(D.Y, D.X) : 0.;
		const double Half = bCone ? Area.halfAngleRadians : UE_DOUBLE_PI;
		const int32 Segments = FMath::Max(1, FMath::CeilToInt(48 * Half / UE_DOUBLE_PI));
		auto Rim = [&](int32 I) {
			const double Angle = Heading - Half + (2 * Half * I / Segments);
			return O + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0) * Area.radius;
		};
		FVector Previous = Rim(0);
		if (bCone) Edge(O, Previous);
		for (int32 I = 1; I <= Segments; ++I)
		{
			const FVector Next = Rim(I);
			Edge(Previous, Next);
			Previous = Next;
		}
		if (bCone) Edge(Previous, O);
	};
	for (const auto& Cast : Casts) Outline(Cast.Value.Area);
	for (const auto& Flash : Activations) Outline(Flash.Area);
}

void FNearbyActors::Despawn(uint64 Id)
{
	check(IsInGameThread());
	RemoveAutoTargetFx(Id);
	Casts.Remove(Id);
	Activations.RemoveAll([Id](const auto& Flash) { return Flash.Caster == Id; });
	TWeakObjectPtr<ANearbyCharacter> Actor;
	TWeakObjectPtr<ANearbyMonster> Monster;
	UWorld* Entry = World.Get();
	const bool bAlive = Entry && !Entry->bIsTearingDown;
	TWeakObjectPtr<AActor> Area;
	if (AreaEffects.RemoveAndCopyValue(Id, Area) && bAlive && Area.IsValid())
	{
		Area->Destroy();
		UE_LOG(LogTemp, Log, TEXT("event=actor_fire_despawn role=R id=%llu | 장판 표시를 제거했습니다."), Id);
	}
	TWeakObjectPtr<AActor> Projectile;
	if (Projectiles.RemoveAndCopyValue(Id, Projectile) && bAlive && Projectile.IsValid())
	{
		Projectile->Destroy();
		UE_LOG(LogTemp, Log, TEXT("event=actor_fire_despawn role=S id=%llu | 투사체 표시를 제거했습니다."), Id);
	}
	if (Actors.RemoveAndCopyValue(Id, Actor) && bAlive && Actor.IsValid()) Actor->Destroy();
	if (Monsters.RemoveAndCopyValue(Id, Monster) && bAlive && Monster.IsValid())
	{
		Monster->FinishDespawn();
		if (Monster.IsValid())
		{
			DepartingMonsters.RemoveAll([](const auto& Item) { return !Item.IsValid(); });
			DepartingMonsters.Add(Monster);
		}
		UE_LOG(LogTemp, Log, TEXT("event=nearby_monster_despawned id=%llu | 주변 몬스터 표시를 지웠습니다."), Id);
	}
}

void FNearbyActors::Clear()
{
	check(IsInGameThread());
	UWorld* EntryWorld = World.Get();
	if (EntryWorld && !EntryWorld->bIsTearingDown)
	{
		for (auto& Entry : AutoTargetFx)
			if (auto* Actor = Entry.Value.Actor.Get()) Actor->Destroy();
		for (auto& Entry : AreaEffects)
			if (auto* Actor = Entry.Value.Get()) Actor->Destroy();
		for (auto& Entry : Projectiles)
			if (auto* Actor = Entry.Value.Get()) Actor->Destroy();
		for (auto& Entry : Actors)
			if (auto* Actor = Entry.Value.Get()) Actor->Destroy();
		for (auto& Item : DepartingMonsters)
			if (auto* Monster = Item.Get()) Monster->Destroy();
		for (auto& Entry : Monsters)
			if (auto* Monster = Entry.Value.Get()) Monster->Destroy();
	}
	AutoTargetFx.Reset();
	Casts.Reset();
	Activations.Reset();
	Actors.Reset();
	AreaEffects.Reset();
	Projectiles.Reset();
	Monsters.Reset();
	DepartingMonsters.Reset();
}
