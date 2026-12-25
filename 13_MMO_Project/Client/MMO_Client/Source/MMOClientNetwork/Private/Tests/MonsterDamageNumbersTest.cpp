#if WITH_DEV_AUTOMATION_TESTS
#include "NearbyMonster.h"
#include "Components/WidgetComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "Layout/ArrangedChildren.h"
#include "Misc/AutomationTest.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
struct FDamageRow
{
	FString Text;
	FSlateRect Bounds;
	FColor Color;
};
void ReadRows(const TSharedRef<SWidget>& Widget, const FGeometry& Geometry, TArray<FDamageRow>& Rows)
{
	if (Widget->GetType() == TEXT("STextBlock"))
	{
		const auto Text = StaticCastSharedRef<STextBlock>(Widget);
		if (Text->GetText().ToString().IsNumeric())
			Rows.Add({Text->GetText().ToString(), Geometry.GetRenderBoundingRect(), Text->GetColorAndOpacity().GetSpecifiedColor().ToFColorSRGB()});
		return;
	}
	FArrangedChildren Children(EVisibility::Visible);
	Widget->ArrangeChildren(Geometry, Children);
	for (int32 I = 0; I < Children.Num(); ++I) ReadRows(Children[I].Widget, Children[I].Geometry, Rows);
}
TArray<FDamageRow> RowsOn(ANearbyMonster& Monster)
{
	TArray<FDamageRow> Rows;
	TInlineComponentArray<UWidgetComponent*> Components(&Monster);
	for (auto* Component : Components)
	{
		const auto Root = Component->GetSlateWidget();
		if (!Component->IsVisible() || !Root) continue;
		Root->SlatePrepass(1.f);
		const FVector2D Size = Root->GetDesiredSize();
		ReadRows(Root.ToSharedRef(), FGeometry::MakeRoot(Size, FSlateLayoutTransform(FVector2f(-Size * Component->GetPivot()))), Rows);
	}
	return Rows;
}
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMonsterDamageNumbersTest, "MMO.GameClient.MonsterDamageNumbers", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMonsterDamageNumbersTest::RunTest(const FString&)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	World->InitializeActorsForPlay(FURL());
	World->BeginPlay();
	auto Spawn = [&](uint64 Id) {
		auto* Actor = World->SpawnActor<ANearbyMonster>();
		Actor->InitializeFromSpawn(Id, nullptr, 1.f, FText::FromString(TEXT("Monster")), 100, 100);
		if (!Actor->HasActorBegunPlay()) Actor->DispatchBeginPlay();
		return Actor;
	};
	// 한 자동화 프레임 안에서 월드를 여러 번 진행하므로 액터 틱의 프레임 중복 방지도 함께 진행한다.
	TGuardValue<uint64> SavedFrameCounter(GFrameCounter, GFrameCounter);
	auto Step = [&](int32 Frames)
	{
		for (int32 I = 0; I < Frames; ++I)
		{
			++GFrameCounter;
			World->Tick(LEVELTICK_All, .01f);
		}
	};
	auto* A = Spawn(1);
	auto* B = Spawn(2);
	A->ApplyHit(11, 89);
	auto Initial = RowsOn(*A);
	Step(40);
	auto Raised = RowsOn(*A);
	if (TestEqual(TEXT("First hit remains"), Raised.Num(), 1) && Initial.Num() == 1)
	{
		const float X = Initial[0].Bounds.GetCenter().X;
		TestTrue(TEXT("Starts slightly off center"), FMath::Abs(X) >= 3.f && FMath::Abs(X) <= 13.f);
		TestTrue(TEXT("Horizontal position stays fixed"), FMath::IsNearlyEqual(X, Raised[0].Bounds.GetCenter().X));
		TestTrue(TEXT("Number rises without another hit"), Raised[0].Bounds.Top < Initial[0].Bounds.Top);
	}
	// 한 번에 온 같은 대상의 여러 타는 간격(0.1초)을 두고 차례로 뜬다. 다른 대상은 따로 센다.
	A->ApplyHit(22, 67);
	A->ApplyHit(33, 34);
	B->ApplyHit(44, 56);
	TestEqual(TEXT("Next hit of a burst waits for the interval"), RowsOn(*A).Num(), 2);
	Step(11);
	auto Burst = RowsOn(*A);
	if (TestEqual(TEXT("Three hits remain"), Burst.Num(), 3))
	{
		for (int32 I = 0; I < Burst.Num(); ++I)
		{
			TestEqual(TEXT("Oldest first"), Burst[I].Text, FString::FromInt(11 * (I+1)));
			TestEqual(TEXT("Damage orange (sRGB)"), Burst[I].Color, FColor(255,138,36));
			if (I) TestTrue(TEXT("Arranged rows do not overlap"), Burst[I-1].Bounds.Bottom <= Burst[I].Bounds.Top);
		}
	}
	auto Other = RowsOn(*B);
	if (TestEqual(TEXT("Separate target"), Other.Num(), 1)) TestEqual(TEXT("Other amount"), Other[0].Text, FString(TEXT("44")));
	Step(98);
	TestEqual(TEXT("Before first expiry"), RowsOn(*A).Num(), 3);
	Step(2);
	TestEqual(TEXT("Only first expires"), RowsOn(*A).Num(), 2);
	A->ApplyHit(34, 0);
	A->BeginDespawn();
	// 늦게 뜬 33도 자기 수명이 지나면 사라진다.
	Step(50);
	TestEqual(TEXT("Other target expired"), RowsOn(*B).Num(), 0);
	if (TestTrue(TEXT("Final hit survives despawn"), IsValid(A)))
	{
		const auto Last = RowsOn(*A);
		if (TestEqual(TEXT("Burst expired independently"), Last.Num(), 1)) TestEqual(TEXT("Final amount"), Last[0].Text, FString(TEXT("34")));
	}
	Step(99);
	if (TestTrue(TEXT("Killing hit lasts full interval"), IsValid(A)))
	{
		TestEqual(TEXT("Killing hit still visible"), RowsOn(*A).Num(), 1);
	}
	Step(2);
	if (TestTrue(TEXT("피해 숫자가 끝나도 시체는 유지"), IsValid(A)))
	{
		TestEqual(TEXT("마지막 피해 숫자 제거"), RowsOn(*A).Num(), 0);
	}
	Step(348);
	if (TestTrue(TEXT("사망 후 4.99초까지 임시 도형 유지"), IsValid(A)))
	{
		TestTrue(TEXT("시체 표시"), A->FindComponentByClass<UStaticMeshComponent>()->IsVisible());
	}
	Step(2);
	TestFalse(TEXT("사망 후 5초가 지나면 임시 도형 제거"), IsValid(A));
	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}
#endif
