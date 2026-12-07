#pragma once

#include "CoreMinimal.h"
#include "GameLoginFacade.h"

class ANearbyCharacter;
class ANearbyMonster;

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
	TMap<uint64, TWeakObjectPtr<ANearbyMonster>> Monsters;
	// 메시 에셋이 없다고 이미 알린 MonsterId. 같은 경고를 스폰마다 되풀이하지 않는다.
	TSet<uint32> MissingMeshMonsterIds;
};
