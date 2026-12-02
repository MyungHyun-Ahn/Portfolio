#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "MMOSelfCharacter.generated.h"

UCLASS()
class MMO_CLIENT_API AMMOSelfCharacter final : public ACharacter
{
	GENERATED_BODY()
public:
	AMMOSelfCharacter();
	uint64 GetNetEntityId() const { return NetEntityId; }
private:
	friend class AMMOEntryGameMode;
	UPROPERTY(VisibleInstanceOnly, Category="MMO")
	uint64 NetEntityId = 0;
};
