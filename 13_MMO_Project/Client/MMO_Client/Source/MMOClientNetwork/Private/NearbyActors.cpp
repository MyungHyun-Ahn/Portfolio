#include "NearbyActors.h"
#include "DamageNumbers.h"
#include "Widgets/SBoxPanel.h"
#include "SkillBarSlots.h"
#include "SlashAnimation.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "GameClientSubsystem.h"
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
#include <algorithm>

namespace
{
AStaticMeshActor* SpawnSkillActor(UWorld& World)
{
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	return World.SpawnActor<AStaticMeshActor>(FVector::ZeroVector, FRotator::ZeroRotator, Params);
}

}

FNearbyActors::FNearbyActors(UWorld& world)
	: World(&world)
	, m_upSelfDamage(MakeUnique<CDamageNumbers>(world))
{
}
FNearbyActors::~FNearbyActors() = default;

TSharedRef<SWidget> FNearbyActors::GetSelfDamageRows() const
{
	return m_upSelfDamage->GetRows();
}

void FNearbyActors::SkillRejected(uint32 Skill, uint32 MessageId)
{
	const char* Message = nullptr;
	if (!GameClientLib::GetText(MessageId, Message)) return;
	UE_LOG(LogTemp, Display, TEXT("event=skill_rejected skill=%u message=%u | %s"), Skill, MessageId, UTF8_TO_TCHAR(Message));
	if (UWorld* Entry = World.Get())
	{
		if (APlayerController* Controller = Entry->GetFirstPlayerController()) Controller->ClientMessage(UTF8_TO_TCHAR(Message));
	}
}

void FNearbyActors::Spawn(uint64 id, int32 xCm, int32 yCm, const wchar_t* pNickname, uint32 hp, uint32 maxHp)
{
	check(IsInGameThread());
	UWorld* pWorld = World.Get();
	if (!pWorld || pWorld->bIsTearingDown)
	{
		return;
	}
	const FVector positionCm(xCm, yCm, 0); // Lvl_FlatTest의 평지, 서버 XY는 cm다.
	ANearbyCharacter* pActor = Characters.FindRef(id).Get();
	if (!pActor)
	{
		pActor = pWorld->SpawnActor<ANearbyCharacter>(positionCm, FRotator::ZeroRotator);
		if (!pActor)
		{
			UE_LOG(LogTemp, Warning, TEXT("event=nearby_spawn_failed id=%llu | 주변 캐릭터를 표시하지 못했습니다."), id);
			return;
		}
		Characters.Add(id, pActor);
	}
	else
	{
		pActor->ResetMovement(positionCm);
	}
	if (hp == 0)
	{
		clearCasterEffects(id);
	}
	pActor->InitializeFromSpawn(pNickname, hp, maxHp);
}

void FNearbyActors::UpdateCharacterNameplates(const FVector& selfPositionCm)
{
	constexpr int32 kMaxNameplates = 50;
	constexpr double kVisibleDistanceScale = 0.9;
	m_nameplateDistances.Reset(Characters.Num());
	for (const auto& entry : Characters)
	{
		if (const auto* pCharacter = entry.Value.Get())
		{
			double distanceSquaredCm2 = FVector::DistSquaredXY(selfPositionCm, pCharacter->GetActorLocation());
			// 경계에서 이름표가 깜빡이지 않도록 이미 보이는 이름표만 10% 가깝게 비교한다.
			if (pCharacter->IsNameplateVisible())
			{
				distanceSquaredCm2 *= FMath::Square(kVisibleDistanceScale);
			}
			m_nameplateDistances.Emplace(distanceSquaredCm2, entry.Key);
		}
	}

	// 전체를 정렬하지 않고 앞에 50명만 모은다. 보정한 거리가 같으면 ID가 작은 쪽을 고른다.
	if (m_nameplateDistances.Num() > kMaxNameplates)
	{
		auto* pFirst = m_nameplateDistances.GetData();
		std::nth_element(pFirst, pFirst + kMaxNameplates, pFirst + m_nameplateDistances.Num());
	}
	for (int32 i = 0; i < m_nameplateDistances.Num(); ++i)
	{
		const uint64 id = m_nameplateDistances[i].Value;
		Characters.FindChecked(id)->SetNameplateVisible(i < kMaxNameplates);
	}
}

void FNearbyActors::SpawnMonster(uint64 Id, int32 X, int32 Y, uint32 MonsterId, uint32 Hp, uint32 MaxHp)
{
	check(IsInGameThread());
	UWorld* Entry = World.Get();
	if (!Entry || Entry->bIsTearingDown) return;
	unsigned int NameStringId = 0;
	unsigned int ScalePercent = 0;
	const char* pMeshAssetPath = nullptr;
	if (!GameClientLib::GetMonster(MonsterId, NameStringId, pMeshAssetPath, ScalePercent))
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
	const FText Name = GameClientLib::GetText(NameStringId, pName) ? FText::FromString(UTF8_TO_TCHAR(pName)) :
		FText::FromString(FString::Printf(TEXT("#%u"), NameStringId));
	Actor->InitializeFromSpawn(Id, Mesh, ScalePercent / 100.f, Name, Hp, MaxHp);
	UE_LOG(LogTemp, Log,
		TEXT("event=nearby_monster_spawned id=%llu monster_id=%u x_cm=%d y_cm=%d mesh=%d scale_percent=%u | 주변 몬스터를 표시했습니다."),
		Id, MonsterId, X, Y, Mesh ? 1 : 0, ScalePercent);
}

void FNearbyActors::SpawnAreaEffect(uint64 Id, uint32 SkillId, const GameClientLib::SSkillArea& Area)
{
	check(IsInGameThread());
	UWorld* Entry = World.Get();
	// 바닥은 원판 메시를 반지름에 맞춰 늘려 그린다. 원이 아닌 지속 범위는 아직 그리지 않는다.
	uint32 CastEffectId = 0, ActivateEffectId = 0, ObjectEffectId = 0;
	const char* GroundMaterial = nullptr;
	if (!Entry || Entry->bIsTearingDown || Area.shape != GameClientLib::EAreaShape::Circle || Area.radius <= 0 ||
		!GameClientLib::GetSkillEffects(SkillId, CastEffectId, ActivateEffectId, ObjectEffectId, GroundMaterial))
	{
		return;
	}
	auto* Actor = AreaEffects.FindRef(Id).Get();
	if (!Actor)
	{
		// 표에 바닥 재질이 없거나 에셋이 없으면 어두운 원기둥으로 대신한다.
		auto* Surface = GroundMaterial ? Cast<UMaterialInterface>(LoadSkillAsset(GroundMaterial)) : nullptr;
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
		const bool bEffect = AttachObjectEffect(*Footprint, ObjectEffectId, false, &Area);
		UE_LOG(LogTemp, Log, TEXT("event=actor_fire_spawn role=R id=%llu ground=%d effect=%d | 서버 장판 표시를 생성했습니다."),
			Id, Surface != nullptr, bEffect);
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
	if (!Entry || Entry->bIsTearingDown || !GameClientLib::GetSkill(Skill, Name, CooldownMs, CastMs, Radius) || !Radius) return;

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
		// 표의 코어 재질과 꼬리 이펙트를 입힌다. 없으면 기본 구체 색으로 남는다.
		uint32 CastEffectId = 0, ActivateEffectId = 0, ObjectEffectId = 0;
		const char* CoreMaterial = nullptr;
		bool bTrail = false;
		bool bCore = false;
		if (GameClientLib::GetSkillEffects(Skill, CastEffectId, ActivateEffectId, ObjectEffectId, CoreMaterial))
		{
			bTrail = AttachObjectEffect(*Actor, ObjectEffectId, true, nullptr);
			if (auto* Core = CoreMaterial ? Cast<UMaterialInterface>(LoadSkillAsset(CoreMaterial)) : nullptr)
			{
				Actor->GetStaticMeshComponent()->SetMaterial(0, Core);
				bCore = true;
			}
		}
		UE_LOG(LogTemp, Log, TEXT("event=actor_fire_spawn role=S id=%llu niagara=%d core=%d | 서버 오브젝트 표시를 생성했습니다."),
			Id, bTrail, bCore);
	}
}

ANearbyMonster* FNearbyActors::FindMonster(uint64 Id) const
{
	return Monsters.FindRef(Id).Get();
}

void FNearbyActors::clearCasterEffects(uint64 id)
{
	// 장판과 투사체는 시전자와 수명이 다르다. 해당 객체의 제거 통지를 기다린다.
	RemoveSkillFx(id);
	Casts.Remove(id);
	Activations.RemoveAll([id](const auto& flash)
		{
			return flash.Caster == id;
		});
}
void FNearbyActors::HpChanged(uint64 id, uint32 hp)
{
	// 본인 HUD는 세션의 체력을 직접 읽는다. 주변 액터는 표시 중인 체력만 바꾼다.
	if (auto* pMonster = FindMonster(id))
	{
		pMonster->ApplyHpChange(hp);
		return;
	}
	if (hp == 0)
	{
		clearCasterEffects(id);
	}
	if (auto* pCharacter = Characters.FindRef(id).Get())
	{
		pCharacter->ApplyHpChange(hp);
	}
}
void FNearbyActors::SkillHit(uint64, uint32, uint64 target, uint32 damage, uint32 hp)
{
	if (auto* pMonster = FindMonster(target))
	{
		pMonster->ApplyHit(damage, hp);
		return;
	}
	if (hp == 0)
	{
		clearCasterEffects(target);
	}
	if (auto* pCharacter = Characters.FindRef(target).Get())
	{
		pCharacter->ApplyHit(damage, hp);
		return;
	}
	// 입장 완료 응답과 첫 피격이 한 번에 올 수 있다. Pawn이 생기기 전에도 이 월드의 숫자를 보관한다.
	auto* pWorld = World.Get();
	auto* pInstance = pWorld ? pWorld->GetGameInstance() : nullptr;
	auto* pSession = pInstance ? pInstance->GetSubsystem<UGameClientSubsystem>() : nullptr;
	uint64 selfId = 0;
	int32 xCm = 0;
	int32 yCm = 0;
	if (pSession && pSession->GetSelfSpawn(pWorld, selfId, xCm, yCm) && selfId == target)
	{
		m_upSelfDamage->Add(damage, FColor(255, 86, 79));
	}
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
	if (auto* Actor = Characters.FindRef(Id).Get()) Actor->ApplyMovement(X, Y, bCorrection, VX, VY);
	if (auto* pMonster = FindMonster(Id))
	{
		pMonster->ApplyMovement(X, Y, bCorrection, VX, VY);
	}
}

void FNearbyActors::SkillCastStarted(uint64 Id, uint32 Skill, double X, double Y, double AimX, double AimY)
{
	if (auto* pMonster = FindMonster(Id))
	{
		pMonster->StartAttack(Skill, FVector2D(AimX - X, AimY - Y));
	}
	RemoveSkillFx(Id, true);
	GameClientLib::SSkillArea Area;
	if (GameClientLib::GetSkillArea(Skill, X, Y, AimX, AimY, Area))
	{
		Casts.Add(Id, FCastOutline{Skill, {AimX, AimY}, Area});
	}
	else Casts.Remove(Id);
	ShowSkillEffect(Id, Skill, true, X, Y, AimX, AimY);
}

void FNearbyActors::SkillCastOriginChanged(uint64 Id, uint32 Skill, double X, double Y)
{
	const auto* Cast = Casts.Find(Id);
	CorrectSkillFx(Id, Skill, {X, Y});
	if (Cast && Cast->Skill == Skill)
	{
		GameClientLib::SSkillArea Area;
		if (GameClientLib::GetSkillArea(Skill, X, Y, Cast->Aim.X, Cast->Aim.Y, Area)) Casts[Id].Area = Area;
		else Casts.Remove(Id);
	}
}

void FNearbyActors::SkillActivated(uint64 Id, uint32 Skill, double X, double Y, double AimX, double AimY)
{
	if (auto* pMonster = FindMonster(Id))
	{
		pMonster->ActivateAttack(Skill, FVector2D(AimX - X, AimY - Y));
	}
	const auto* Cast = Casts.Find(Id);
	if (Cast && Cast->Skill == Skill)
	{
		RemoveSkillFx(Id, true);
		Casts.Remove(Id);
	}
	const bool bEffectShown = ShowSkillEffect(Id, Skill, false, X, Y, AimX, AimY);
	if (Skill == MMOSkillBar::Slash.SkillId && World.IsValid())
	{
		AActor* Caster = Characters.FindRef(Id).Get();
		auto* GI = World->GetGameInstance();
		auto* Session = GI ? GI->GetSubsystem<UGameClientSubsystem>() : nullptr;
		uint64 SelfId;
		int32 SelfX, SelfY;
		if (Session && Session->GetSelfSpawn(World.Get(), SelfId, SelfX, SelfY) && SelfId == Id)
			if (auto* PC = GI->GetFirstLocalPlayerController(World.Get())) Caster = PC->GetPawn();
		const FVector Direction = FVector(AimX - X, AimY - Y, 0).GetSafeNormal();
		if (Caster)
			if (auto* Animation = Caster->FindComponentByClass<USlashAnimation>()) Animation->Play(Direction);
		// 발동 이펙트를 그리지 못했으면 칼 궤적을 선으로 대신 그린다.
		if (auto* Lines = bEffectShown ? nullptr : World->GetLineBatcher(UWorld::ELineBatcherType::WorldPersistent))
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
	GameClientLib::SSkillArea Area;
	if (GameClientLib::GetSkillArea(Skill, X, Y, AimX, AimY, Area))
	{
		Activations.Add(FActivationOutline{Id, Area, 0.25});
	}
}

void FNearbyActors::StepSkillFx(double Seconds)
{
	if (!m_upSelfDamage->IsEmpty() && World.IsValid())
	{
		m_upSelfDamage->Update();
	}
	for (auto It = SkillFxActors.CreateIterator(); It; ++It)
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
	auto Outline = [&](const GameClientLib::SSkillArea& Area)
	{
		using GameClientLib::EAreaShape;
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
	clearCasterEffects(Id);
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
	if (Characters.RemoveAndCopyValue(Id, Actor) && bAlive && Actor.IsValid()) Actor->Destroy();
	if (Monsters.RemoveAndCopyValue(Id, Monster) && bAlive && Monster.IsValid())
	{
		Monster->BeginDespawn();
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
		for (auto& Entry : SkillFxActors)
			if (auto* Actor = Entry.Value.Actor.Get()) Actor->Destroy();
		for (auto& Entry : AreaEffects)
			if (auto* Actor = Entry.Value.Get()) Actor->Destroy();
		for (auto& Entry : Projectiles)
			if (auto* Actor = Entry.Value.Get()) Actor->Destroy();
		for (auto& Entry : Characters)
			if (auto* Actor = Entry.Value.Get()) Actor->Destroy();
		for (auto& Item : DepartingMonsters)
			if (auto* Monster = Item.Get()) Monster->Destroy();
		for (auto& Entry : Monsters)
			if (auto* Monster = Entry.Value.Get()) Monster->Destroy();
	}
	m_upSelfDamage->Clear();
	SkillFxActors.Reset();
	Casts.Reset();
	Activations.Reset();
	Characters.Reset();
	m_nameplateDistances.Reset();
	AreaEffects.Reset();
	Projectiles.Reset();
	Monsters.Reset();
	DepartingMonsters.Reset();
}
