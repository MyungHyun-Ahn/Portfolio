#pragma once

#include "CoreMinimal.h"
#include "GameClientFacade.h"

class AActor;
class ANearbyCharacter;
class ANearbyMonster;

namespace SkillFx
{
	// Effect 표의 축별 크기에, 원본 아트 치수가 있으면 판정 범위에 맞춘 배율을 곱한다.
	// 원·부채꼴은 반지름으로 X·Y를, 직사각형은 길이로 X·폭으로 Y를 늘린다. 범위가 없으면 표의 크기 그대로다.
	FVector GetEffectScale(const GameClientLib::SEffect& Effect, const GameClientLib::SSkillArea* Area);
}

class FNearbyActors final : public GameClientLib::IGameClientListener
{
public:
	explicit FNearbyActors(UWorld& world);
	~FNearbyActors();
	TSharedRef<class SWidget> GetSelfDamageRows() const;
	void Spawn(uint64 id, int32 xCm, int32 yCm, const wchar_t* pNickname, uint32 hp, uint32 maxHp) override;
	void UpdateCharacterNameplates(const FVector& selfPositionCm);
	void SpawnMonster(uint64 Id, int32 X, int32 Y, uint32 MonsterId, uint32 Hp, uint32 MaxHp) override;
	void SpawnAreaEffect(uint64 Id, uint32 SkillId, const GameClientLib::SSkillArea& Area) override;
	void SpawnProjectile(uint64 Id, int32 X, int32 Y, uint64 Caster, uint32 Skill) override;
	void SkillRejected(uint32 Skill, uint32 MessageId) override;
	void HpChanged(uint64 id, uint32 hp) override;
	void SkillHit(uint64 caster, uint32 skill, uint64 target, uint32 damage, uint32 hp) override;
	ANearbyMonster* FindMonster(uint64 Id) const;
	void SkillCastStarted(uint64 Id, uint32 Skill, double X, double Y, double AimX, double AimY) override;
	void SkillCastOriginChanged(uint64 Id, uint32 Skill, double X, double Y) override;
	void SkillActivated(uint64 Id, uint32 Skill, double X, double Y, double AimX, double AimY) override;
	void DrawSkillAreas(class ULineBatchComponent& Lines, double FloorZ) const;
	void StepSkillFx(double Seconds);
	void Despawn(uint64 Id) override;
	void Clear() override;
	void Move(uint64 Id, double X, double Y, bool bCorrection, double VX, double VY) override;
private:
	void clearCasterEffects(uint64 id);

private:
	// 시전 예고와 발동 이펙트 하나다. 표시 시간이 지나면 지운다. 메시 이펙트면 Phase 재질을 0→1로 진행한다.
	struct FSkillFx
	{
		TWeakObjectPtr<AActor> Actor;
		FVector2D Aim;
		uint32 Skill;
		bool bWindup;
		double SecondsLeft;
		double Duration;
		TWeakObjectPtr<UMaterialInstanceDynamic> Material;
	};
	TMultiMap<uint64, FSkillFx> SkillFxActors;
	// 없다고 이미 알린 에셋 경로. 같은 경고를 스킬마다 되풀이하지 않는다.
	TSet<FString> ReportedMissingAssets;
	// 표의 에셋 경로(/Game/폴더/이름.이름)를 읽는다. 없거나 읽지 못하면 한 번만 경고하고 nullptr이다.
	UObject* LoadSkillAsset(const char* Path);
	// 스킬의 시전(bWindup) 또는 발동 이펙트를 그린다. 판정 범위가 있으면 그 기준점과 크기를, 없으면 시전자 자리를 쓴다.
	bool ShowSkillEffect(uint64 Id, uint32 Skill, bool bWindup, double X, double Y, double AimX, double AimY);
	bool ShowEffect(uint64 Id, uint32 Skill, uint32 EffectId, bool bWindup, FVector2D Origin, FVector2D Aim,
		const GameClientLib::SSkillArea* Area, double DefaultSeconds);
	// 지속 범위·투사체 객체에 객체 이펙트(Niagara)를 붙인다. 지속 범위는 판정 범위를 넘겨 크기를 맞춘다.
	// 투사체 꼬리는 진행 반대편을 향한다. 붙였으면 true다.
	bool AttachObjectEffect(class AStaticMeshActor& Owner, uint32 EffectId, bool bTrail, const GameClientLib::SSkillArea* Area);
	void CorrectSkillFx(uint64 Id, uint32 Skill, FVector2D Origin);
	void RemoveSkillFx(uint64 Id, bool bWindupOnly = false);
	struct FCastOutline
	{
		uint32 Skill;
		FVector2D Aim;
		GameClientLib::SSkillArea Area;
	};
	struct FActivationOutline
	{
		uint64 Caster;
		GameClientLib::SSkillArea Area;
		double Remaining;
	};
	TMap<uint64, FCastOutline> Casts;
	TArray<FActivationOutline> Activations;
	TWeakObjectPtr<UWorld> World;
	TUniquePtr<class CDamageNumbers> m_upSelfDamage;
	TMap<uint64, TWeakObjectPtr<ANearbyCharacter>> Characters;
	TArray<TPair<double, uint64>> m_nameplateDistances;
	TMap<uint64, TWeakObjectPtr<ANearbyMonster>> Monsters;
	TMap<uint64, TWeakObjectPtr<AActor>> Projectiles;
	TMap<uint64, TWeakObjectPtr<AActor>> AreaEffects;
	TArray<TWeakObjectPtr<ANearbyMonster>> DepartingMonsters;
	// 메시 에셋이 없다고 이미 알린 MonsterId. 같은 경고를 스폰마다 되풀이하지 않는다.
	TSet<uint32> MissingMeshMonsterIds;
};
