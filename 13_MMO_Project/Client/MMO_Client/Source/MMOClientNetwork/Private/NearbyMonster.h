#pragma once

#include "GameFramework/Actor.h"
#include "NearbyMonster.generated.h"

class USkeletalMesh;
class UStaticMeshComponent;
class UWidgetComponent;

// 주변 몬스터의 표시다. Pawn이 아니며 컨트롤러와 입력을 소유하지 않는다. 충돌도 없다.
UCLASS()
class ANearbyMonster final : public AActor
{
	GENERATED_BODY()
public:
	ANearbyMonster();
	// Monster 표의 값으로 겉모습을 정한다. Mesh가 nullptr이면 임시 도형으로 표시한다. Scale은 1이 메시 원래 크기다.
	void SetAppearance(USkeletalMesh* Mesh, float Scale, const FText& Name);
private:
	UPROPERTY()
	TObjectPtr<USkeletalMeshComponent> Body;
	// 메시 에셋이 없을 때 대신 보이는 상자.
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Placeholder;
	// 머리 위 이름표. 화면 공간에 그려 항상 카메라를 향하고, 화면 글꼴을 쓰므로 한글이 나온다.
	UPROPERTY()
	TObjectPtr<UWidgetComponent> NameLabel;
};
