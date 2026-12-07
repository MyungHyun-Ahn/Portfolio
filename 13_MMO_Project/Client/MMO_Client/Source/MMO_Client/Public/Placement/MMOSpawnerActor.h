#pragma once

#include "CoreMinimal.h"
#include "Placement/MMOPlacedObject.h"
#include "MMOSpawnerActor.generated.h"

class UDrawSphereComponent;

// 몬스터 스포너의 배치다. 무엇을 얼마나 자주 내는지는 Spawner 표가 정하고, 여기서는 어디에 어느 범위로 내는지만 정한다.
UCLASS(NotBlueprintable)
class MMO_CLIENT_API AMMOSpawnerActor final : public AMMOPlacedObject
{
	GENERATED_BODY()
public:
	AMMOSpawnerActor();
	uint32 GetSpawnerId() const { return SpawnerId; }
	uint32 GetRadiusCm() const { return RadiusCm; }
#if WITH_EDITOR
	virtual void OnConstruction(const FTransform& Transform) override;
#endif
private:
	// Spawner 표의 키.
	UPROPERTY(EditAnywhere, Category="Spawner", meta=(ClampMin=1))
	uint32 SpawnerId = 1;
	// 스폰 반경(cm). 0이면 중심점에만 스폰한다.
	UPROPERTY(EditAnywhere, Category="Spawner", meta=(ClampMin=0))
	uint32 RadiusCm = 0;
#if WITH_EDITORONLY_DATA
	// 에디터에서만 보이는 반경 표시.
	UPROPERTY()
	TObjectPtr<UDrawSphereComponent> RadiusPreview;
#endif
};
