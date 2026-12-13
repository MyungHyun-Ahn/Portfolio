#pragma once

#include "CoreMinimal.h"
#include "UObject/SoftObjectPath.h"
#include "SkillFxSettings.generated.h"

USTRUCT()
struct FSkillFxSelection
{
	GENERATED_BODY()

	UPROPERTY() FSoftObjectPath System;
	UPROPERTY() float DisplaySeconds = 0.f;
	UPROPERTY() float PlaybackRate = 1.f;
	UPROPERTY() FVector Offset = FVector::ZeroVector;
	UPROPERTY() FRotator Rotation = FRotator::ZeroRotator;
	UPROPERTY() FVector Scale = FVector::OneVector;
	UPROPERTY() TMap<FName, float> Floats;
	UPROPERTY() TMap<FName, FLinearColor> Colors;
	UPROPERTY() TMap<FName, FVector> Vectors;
	// Niagara Position 형식. 조준 클릭 거리가 아니라 테이블의 끝점을 전달한다.
	UPROPERTY() FName EndPosition;
	UPROPERTY() FName LocalBeamEnd;
};

UCLASS(Config=Game, DefaultConfig)
class USkillFxSettings : public UObject
{
	GENERATED_BODY()

public:
	const FSkillFxSelection* FindSelection(uint32 Skill) const;

	UPROPERTY(Config) FSkillFxSelection Q;
	UPROPERTY(Config) FSkillFxSelection W;
	UPROPERTY(Config) FSkillFxSelection E;
	UPROPERTY(Config) FSkillFxSelection A;
	// 지속형 이펙트는 시전 시간이 아닌 서버 오브젝트의 수명을 따른다.
	UPROPERTY(Config) FSoftObjectPath ActorFireSystem;
	UPROPERTY(Config) FSoftObjectPath ProjectileCoreMaterial;
	UPROPERTY(Config) FSoftObjectPath PillarGroundMaterial;
	UPROPERTY(Config) float ProjectileFireScale = 1.f;
	// 스케일 1인 원본 이펙트의 반경. 스킬 판정 반경은 테이블에서 읽는다.
	UPROPERTY(Config) float WhirlwindArtRadiusCm = 0.f;
};
