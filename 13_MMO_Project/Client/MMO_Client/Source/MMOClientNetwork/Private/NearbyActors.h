#pragma once

#include "CoreMinimal.h"
#include "GameLoginFacade.h"

class ANearbyCharacter;

class FNearbyActors final : public GameLoginBridge::INearbyActors
{
public:
	explicit FNearbyActors(UWorld& EntryWorld) : World(&EntryWorld) {}
	void Spawn(uint64 Id, int32 X, int32 Y, const wchar_t* Nickname) override;
	void SpawnMonster(uint64 Id, int32 X, int32 Y, uint32 MonsterId) override;
	void Despawn(uint64 Id) override;
	void Clear() override;
	void Move(uint64 Id, double X, double Y, bool bCorrection, double VX, double VY) override;
private:
	TWeakObjectPtr<UWorld> World;
	TMap<uint64, TWeakObjectPtr<ANearbyCharacter>> Actors;
};
