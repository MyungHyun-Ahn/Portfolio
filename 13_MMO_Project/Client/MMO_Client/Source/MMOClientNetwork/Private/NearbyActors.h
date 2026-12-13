#pragma once

#include "CoreMinimal.h"
#include "GameLoginFacade.h"

class AActor;
class ANearbyCharacter;
class ANearbyMonster;

namespace AutoTargetVfx
{
	bool GetActivationScale(uint32 Skill, const GameLoginBridge::SSkillArea& Area, FVector& OutScale);
}

class FNearbyActors final : public GameLoginBridge::INearbyActors
{
public:
	explicit FNearbyActors(UWorld& EntryWorld) : World(&EntryWorld) {}
	void Spawn(uint64 Id, int32 X, int32 Y, const wchar_t* Nickname) override;
	void SpawnMonster(uint64 Id, int32 X, int32 Y, uint32 MonsterId, uint32 Hp, uint32 MaxHp) override;
	void SpawnAreaEffect(uint64 Id, uint32 SkillId, const GameLoginBridge::SSkillArea& Area) override;
	void SpawnProjectile(uint64 Id, int32 X, int32 Y, uint64 Caster, uint32 Skill) override;
	void SkillRejected(uint32 Skill, uint32 MessageId) override;
	void SkillHit(uint64 Caster, uint32 Skill, uint64 Target, uint32 Damage, uint32 Hp) override;
	ANearbyMonster* FindMonster(uint64 Id) const;
	void SkillCastStarted(uint64 Id, uint32 Skill, double X, double Y, double AimX, double AimY) override;
	void SkillCastOriginChanged(uint64 Id, uint32 Skill, double X, double Y) override;
	void SkillActivated(uint64 Id, uint32 Skill, double X, double Y, double AimX, double AimY) override;
	void DrawSkillAreas(class ULineBatchComponent& Lines, double FloorZ) const;
	void StepSkillFlashes(double Seconds);
	void Despawn(uint64 Id) override;
	void Clear() override;
	void Move(uint64 Id, double X, double Y, bool bCorrection, double VX, double VY) override;
private:
	struct FAutoTargetFx
	{
		TWeakObjectPtr<AActor> Actor;
		FVector2D Aim;
		uint32 Skill;
		bool bWindup;
		double SecondsLeft;
		double Duration;
		TWeakObjectPtr<UMaterialInstanceDynamic> Material;
	};
	TMultiMap<uint64, FAutoTargetFx> AutoTargetFx;
	TSet<FSoftObjectPath> ReportedWhirlwindAssets;
	bool ShowSelectedFx(uint64 Id, uint32 Skill, FVector2D Origin, FVector2D Aim, FVector Scale, double Reach, double Duration);
	void ShowAutoTargetFx(uint64 Id, uint32 Skill, bool bWindup, FVector2D Aim, const GameLoginBridge::SSkillArea& Area);
	void CorrectAutoTargetFx(uint64 Id, uint32 Skill, FVector2D Origin);
	void RemoveAutoTargetFx(uint64 Id, bool bWindupOnly = false);
	struct FCastOutline
	{
		uint32 Skill;
		FVector2D Aim;
		GameLoginBridge::SSkillArea Area;
	};
	struct FActivationOutline
	{
		uint64 Caster;
		GameLoginBridge::SSkillArea Area;
		double Remaining;
	};
	TMap<uint64, FCastOutline> Casts;
	TArray<FActivationOutline> Activations;
	TWeakObjectPtr<UWorld> World;
	TMap<uint64, TWeakObjectPtr<ANearbyCharacter>> Actors;
	TMap<uint64, TWeakObjectPtr<ANearbyMonster>> Monsters;
	TMap<uint64, TWeakObjectPtr<AActor>> Projectiles;
	TMap<uint64, TWeakObjectPtr<AActor>> AreaEffects;
	TArray<TWeakObjectPtr<ANearbyMonster>> DepartingMonsters;
	// 메시 에셋이 없다고 이미 알린 MonsterId. 같은 경고를 스폰마다 되풀이하지 않는다.
	TSet<uint32> MissingMeshMonsterIds;
};
