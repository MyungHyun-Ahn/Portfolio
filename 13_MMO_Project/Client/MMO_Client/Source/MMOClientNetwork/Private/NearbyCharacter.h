#pragma once

#include "GameFramework/Actor.h"
#include "NearbyCharacter.generated.h"

class UTextRenderComponent;

// 주변 표시는 Pawn이 아니며 컨트롤러와 입력을 소유하지 않는다.
UCLASS()
class ANearbyCharacter final : public AActor
{
	GENERATED_BODY()
public:
	ANearbyCharacter();
	void SetNickname(const wchar_t* Nickname);
private:
	UPROPERTY()
	TObjectPtr<UTextRenderComponent> NameLabel;
};
