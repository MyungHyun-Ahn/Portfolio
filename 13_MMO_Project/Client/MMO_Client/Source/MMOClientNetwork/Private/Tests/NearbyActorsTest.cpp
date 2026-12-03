#if WITH_DEV_AUTOMATION_TESTS
#include "NearbyActors.h"
#include "NearbyCharacter.h"
#include "Components/TextRenderComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNearbyActorTest, "MMO.GameClient.NearbyActors", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNearbyActorTest::RunTest(const FString&)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	FNearbyActors Nearby(*World);
	constexpr uint64 Id = 0x100000001ULL;
	Nearby.Spawn(Id, -121, 212, TEXT("첫 이름"));
	TActorIterator<ANearbyCharacter> First(World);
	ANearbyCharacter* A = First ? *First : nullptr;
	if (TestNotNull(TEXT("첫 통지에서 Actor 생성"), A))
	{
		TestEqual(TEXT("초기 X"), A->GetActorLocation().X, -121.0);
		Nearby.Spawn(Id, 34, -56, TEXT("새 이름"));
		TestEqual(TEXT("같은 Actor의 X"), A->GetActorLocation().X, 34.0);
		TestEqual(TEXT("같은 Actor의 Y"), A->GetActorLocation().Y, -56.0);
		TestEqual(TEXT("닉네임 갱신"), A->FindComponentByClass<UTextRenderComponent>()->Text.ToString(), FString(TEXT("새 이름")));
		Nearby.Spawn(1, 0, 0, TEXT("새 이름"));
		Nearby.Despawn(Id);
		Nearby.Despawn(Id);
		TestFalse(TEXT("A 제거"), IsValid(A));
		int32 Remaining = 0;
		for (TActorIterator<ANearbyCharacter> It(World); It; ++It) ++Remaining;
		TestEqual(TEXT("다른 ID만 유지"), Remaining, 1);
		Nearby.Clear();
		TestFalse(TEXT("세션 표시 정리"), !!TActorIterator<ANearbyCharacter>(World));
	}
	// During teardown the world owns destruction; both operations must still forget IDs.
	Nearby.Spawn(Id, 0, 0, TEXT("A"));
	Nearby.Spawn(1, 0, 0, TEXT("B"));
	World->bIsTearingDown = true;
	Nearby.Despawn(Id);
	Nearby.Clear();
	World->bIsTearingDown = false;
	Nearby.Spawn(Id, 0, 0, TEXT("new A"));
	Nearby.Spawn(1, 0, 0, TEXT("new B"));
	Nearby.Clear();
	int32 OwnedByWorld = 0;
	for (TActorIterator<ANearbyCharacter> It(World); It; ++It) ++OwnedByWorld;
	TestEqual(TEXT("Teardown leaves both original actors to the world"), OwnedByWorld, 2);
	World->DestroyWorld(false);
	return true;
}
#endif
