#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MMOPlacedObject.generated.h"

// 레벨에 놓아 서버 배치 데이터(MapPlacement 표)로 내보내는 대상이다. 게임에는 들어가지 않는다(에디터 전용).
// 위치는 액터의 XY를 쓴다. PlacementId는 두지 않는다. 내보낼 때 액터 이름순으로 매긴다.
UCLASS(Abstract, NotBlueprintable)
class MMO_CLIENT_API AMMOPlacedObject : public AActor
{
	GENERATED_BODY()
public:
	AMMOPlacedObject();
};
