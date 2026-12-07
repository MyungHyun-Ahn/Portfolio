#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING
#include "GameLoginSubsystem.h"
#include "Containers/Ticker.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{
	// 테스트 러너가 소유한 loopback peer로만 실행한다. 승인이나 거절은 주입하지 않고, 화면의 맵 이동 패널이 부르는 것과 같은 함수만 부른다.
	// 입장을 마치면 없는 맵(9)으로 한 번, 그 응답이 온 뒤 필드(2)로 한 번 요청한다. 응답 전의 두 번째 요청은 거절되므로 다음 틱에 다시 건다.
	FAutoConsoleCommandWithWorld MapMoveWire(TEXT("MMO.Test.MapMove"), TEXT("Request map moves against a test-owned peer"),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* Initial)
		{
			if (!Initial || !Initial->IsGameWorld() || !FParse::Param(FCommandLine::Get(), TEXT("MapMoveWire"))) return;
			auto* Instance = Initial->GetGameInstance();
			if (!Instance) return;
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(Instance, [Instance, Step = 0](float) mutable
			{
				auto* World = Instance->GetWorld();
				auto* Login = Instance->GetSubsystem<UGameLoginSubsystem>();
				uint64 Id = 0;
				int32 X = 0, Y = 0;
				if (!World || !Login || !Login->GetSelfSpawn(World, Id, X, Y)) return true;
				if (Login->RequestWorldMove(World, Step == 0 ? 9 : 2))
				{
					++Step;
					UE_LOG(LogTemp, Display, TEXT("event=map_move_wire step=%d"), Step);
				}
				return Step < 2;
			}));
		}));
}
#endif
