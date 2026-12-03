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
