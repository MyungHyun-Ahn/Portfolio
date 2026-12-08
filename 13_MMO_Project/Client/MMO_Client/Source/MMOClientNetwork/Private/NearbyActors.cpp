#include "NearbyActors.h"
#include "NearbyCharacter.h"
#include "Components/LineBatchComponent.h"
#include "NearbyMonster.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "Misc/PackageName.h"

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

void FNearbyActors::SpawnMonster(uint64 Id, int32 X, int32 Y, uint32 MonsterId)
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
	Actor->SetAppearance(Mesh, ScalePercent / 100.f, Name);
	UE_LOG(LogTemp, Log,
		TEXT("event=nearby_monster_spawned id=%llu monster_id=%u x_cm=%d y_cm=%d mesh=%d scale_percent=%u | 주변 몬스터를 표시했습니다."),
		Id, MonsterId, X, Y, Mesh ? 1 : 0, ScalePercent);
}

void FNearbyActors::Move(uint64 Id, double X, double Y, bool bCorrection, double VX, double VY)
{
	check(IsInGameThread());
	UWorld* Entry = World.Get();
	if (!Entry || Entry->bIsTearingDown) return;
	if (auto* Actor = Actors.FindRef(Id).Get()) Actor->ApplyMovement(X, Y, bCorrection, VX, VY);
}

void FNearbyActors::SkillCastStarted(uint64 Id, uint32 Skill, double X, double Y, double AimX, double AimY)
{
	GameLoginBridge::SSkillArea Area;
	if (GameLoginBridge::GetSkillArea(Skill, X, Y, AimX, AimY, Area))
		Casts.Add(Id, FCastOutline{Skill, {AimX, AimY}, Area});
	else Casts.Remove(Id);
}

void FNearbyActors::SkillCastOriginChanged(uint64 Id, uint32 Skill, double X, double Y)
{
	const auto* Cast = Casts.Find(Id);
	if (Cast && Cast->Skill == Skill) SkillCastStarted(Id, Skill, X, Y, Cast->Aim.X, Cast->Aim.Y);
}

void FNearbyActors::SkillActivated(uint64 Id, uint32 Skill, double X, double Y, double AimX, double AimY)
{
	const auto* Cast = Casts.Find(Id);
	if (Cast && Cast->Skill == Skill) Casts.Remove(Id);
	GameLoginBridge::SSkillArea Area;
	if (GameLoginBridge::GetSkillArea(Skill, X, Y, AimX, AimY, Area))
		Activations.Add(FActivationOutline{Id, Area, 0.25});
}

void FNearbyActors::StepSkillFlashes(double Seconds)
{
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
	Casts.Remove(Id);
	Activations.RemoveAll([Id](const auto& Flash) { return Flash.Caster == Id; });
	TWeakObjectPtr<ANearbyCharacter> Actor;
	TWeakObjectPtr<ANearbyMonster> Monster;
	UWorld* Entry = World.Get();
	const bool bAlive = Entry && !Entry->bIsTearingDown;
	if (Actors.RemoveAndCopyValue(Id, Actor) && bAlive && Actor.IsValid()) Actor->Destroy();
	if (Monsters.RemoveAndCopyValue(Id, Monster) && bAlive && Monster.IsValid())
	{
		Monster->Destroy();
		UE_LOG(LogTemp, Log, TEXT("event=nearby_monster_despawned id=%llu | 주변 몬스터 표시를 지웠습니다."), Id);
	}
}

void FNearbyActors::Clear()
{
	check(IsInGameThread());
	UWorld* EntryWorld = World.Get();
	if (EntryWorld && !EntryWorld->bIsTearingDown)
	{
		for (auto& Entry : Actors)
			if (auto* Actor = Entry.Value.Get()) Actor->Destroy();
		for (auto& Entry : Monsters)
			if (auto* Monster = Entry.Value.Get()) Monster->Destroy();
	}
	Casts.Reset();
	Activations.Reset();
	Actors.Reset();
	Monsters.Reset();
}
