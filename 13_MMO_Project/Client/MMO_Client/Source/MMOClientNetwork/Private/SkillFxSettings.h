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
	UPROPERTY(Config) FSkillFxSelection Q;
	UPROPERTY(Config) FSkillFxSelection W;
	UPROPERTY(Config) FSkillFxSelection E;
};
