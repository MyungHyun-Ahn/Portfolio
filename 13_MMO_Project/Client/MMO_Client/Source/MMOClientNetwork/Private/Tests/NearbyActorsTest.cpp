#if WITH_DEV_AUTOMATION_TESTS
#include "NearbyActors.h"
#include "NearbyMonster.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "NearbyCharacter.h"
#include "HealthWidgetTest.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNearbyActorTest, "MMO.GameClient.NearbyActors", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNearbyActorTest::RunTest(const FString&)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	FNearbyActors Nearby(*World);
	constexpr uint64 Id = 0x100000001ULL;
	Nearby.Spawn(Id, -121, 212, TEXT("첫 이름"), 80, 100);
	TActorIterator<ANearbyCharacter> First(World);
	ANearbyCharacter* A = First ? *First : nullptr;
	if (TestNotNull(TEXT("첫 통지에서 Actor 생성"), A))
	{
		TestEqual(TEXT("초기 X"), A->GetActorLocation().X, -121.0);
		Nearby.Spawn(Id, 34, -56, TEXT("새 이름"), 80, 100);
		TestEqual(TEXT("같은 Actor의 X"), A->GetActorLocation().X, 34.0);
		TestEqual(TEXT("같은 Actor의 Y"), A->GetActorLocation().Y, -56.0);
		TestEqual(TEXT("닉네임 갱신"), ReadNearbyName(*A), FString(TEXT("새 이름")));
		Nearby.Spawn(1, 0, 0, TEXT("새 이름"), 80, 100);
		Nearby.Despawn(Id);
		Nearby.Despawn(Id);
		TestFalse(TEXT("A 제거"), IsValid(A));
		int32 Remaining = 0;
		for (TActorIterator<ANearbyCharacter> It(World); It; ++It) ++Remaining;
		TestEqual(TEXT("다른 ID만 유지"), Remaining, 1);
		Nearby.Clear();
		TestFalse(TEXT("세션 표시 정리"), !!TActorIterator<ANearbyCharacter>(World));
	}
	// 선택은 임시 도형에서도 가능하고 이동·카메라 트레이스는 그대로 통과한다.
	auto* Monster = World->SpawnActor<ANearbyMonster>();
	if (TestNotNull(TEXT("몬스터 임시 도형"), Monster))
	{
		Monster->InitializeFromSpawn(1, nullptr, .55f, FText::FromString(TEXT("Hyena")), 100, 100);
		auto* Body = Monster->FindComponentByClass<UStaticMeshComponent>();
		auto* Select = Monster->FindComponentByClass<UBoxComponent>();
		TestTrue(TEXT("임시 메시 표시"), Body && Body->GetStaticMesh() && Body->IsVisible());
		if (TestNotNull(TEXT("선택 충돌체"), Select))
		{
			TestEqual(TEXT("선택 트레이스"), Select->GetCollisionResponseToChannel(ECC_GameTraceChannel1), ECR_Block);
			TestEqual(TEXT("카메라 통과"), Select->GetCollisionResponseToChannel(ECC_Camera), ECR_Ignore);
			TestEqual(TEXT("바닥 트레이스 제외"), Select->GetCollisionObjectType(), ECC_WorldDynamic);
			Monster->ApplyHit(100, 0);
			TestEqual(TEXT("사망한 대상 선택 해제"), Select->GetCollisionEnabled(), ECollisionEnabled::NoCollision);
		}
		Monster->Destroy();
	}

	// During teardown the world owns destruction; both operations must still forget IDs.
	Nearby.Spawn(Id, 0, 0, TEXT("A"), 80, 100);
	Nearby.Spawn(1, 0, 0, TEXT("B"), 80, 100);
	World->bIsTearingDown = true;
	Nearby.Despawn(Id);
	Nearby.Clear();
	World->bIsTearingDown = false;
	Nearby.Spawn(Id, 0, 0, TEXT("new A"), 80, 100);
	Nearby.Spawn(1, 0, 0, TEXT("new B"), 80, 100);
	Nearby.Clear();
	int32 OwnedByWorld = 0;
	for (TActorIterator<ANearbyCharacter> It(World); It; ++It) ++OwnedByWorld;
	TestEqual(TEXT("Teardown leaves both original actors to the world"), OwnedByWorld, 2);
	World->DestroyWorld(false);
	return true;
}
#endif
