#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING
#include "GameClientSubsystem.h"
#include "Containers/Ticker.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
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
			const bool bWatchArea = FParse::Param(FCommandLine::Get(), TEXT("WatchMapArea"));
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(Instance, [Instance, bWatchArea, Step = 0, TownId = uint64(0), Area = TWeakObjectPtr<AStaticMeshActor>()](float) mutable
			{
				auto* World = Instance->GetWorld();
				auto* Session = Instance->GetSubsystem<UGameClientSubsystem>();
				uint64 Id = 0;
				int32 X = 0, Y = 0;
				if (!World || !Session || !Session->GetSelfSpawn(World, Id, X, Y)) return true;
				if (bWatchArea && Step == 0 && !Area.IsValid())
				{
					for (TActorIterator<AStaticMeshActor> It(World); It; ++It)
					{
						if (It->ActorHasTag(TEXT("SkillAreaEffect")))
						{
							TownId = Id;
							Area = *It;
							break;
						}
					}
					if (!Area.IsValid()) return true;
				}
				if (Step == 2)
				{
					if (Id == TownId) return true;
					UE_LOG(LogTemp, Display, TEXT("event=map_area_cleared alive=%d"), Area.IsValid());
					return false;
				}
				if (Session->RequestWorldMove(World, Step == 0 ? 9 : 2))
				{
					++Step;
					UE_LOG(LogTemp, Display, TEXT("event=map_move_wire step=%d area_alive=%d"), Step, Area.IsValid());
				}
				return Step < 2 || bWatchArea;
			}));
		}));
}
#endif
