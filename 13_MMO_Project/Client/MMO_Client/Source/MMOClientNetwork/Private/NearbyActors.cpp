#include "NearbyActors.h"
#include "NearbyCharacter.h"
#include "Engine/World.h"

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
	// 몬스터 Actor(메시, 이름표)는 019의 UE 단계에서 붙인다. 그때까지는 받은 사실만 남긴다.
	// 등록하지 않으므로 뒤따르는 Despawn은 찾지 못하고 지나간다.
	UE_LOG(LogTemp, Log, TEXT("event=nearby_monster_spawned id=%llu monster_id=%u x_cm=%d y_cm=%d | 주변 몬스터를 받았습니다."), Id, MonsterId, X, Y);
}

void FNearbyActors::Move(uint64 Id, double X, double Y, bool bCorrection, double VX, double VY)
{
	check(IsInGameThread());
	UWorld* Entry = World.Get();
	if (!Entry || Entry->bIsTearingDown) return;
	if (auto* Actor = Actors.FindRef(Id).Get()) Actor->ApplyMovement(X, Y, bCorrection, VX, VY);
}

void FNearbyActors::Despawn(uint64 Id)
{
	check(IsInGameThread());
	TWeakObjectPtr<ANearbyCharacter> Actor;
	UWorld* Entry = World.Get();
	if (Actors.RemoveAndCopyValue(Id, Actor) && Entry && !Entry->bIsTearingDown && Actor.IsValid()) Actor->Destroy();
}

void FNearbyActors::Clear()
{
	check(IsInGameThread());
	UWorld* EntryWorld = World.Get();
	if (EntryWorld && !EntryWorld->bIsTearingDown)
	{
		for (auto& Entry : Actors)
			if (auto* Actor = Entry.Value.Get()) Actor->Destroy();
	}
	Actors.Reset();
}
