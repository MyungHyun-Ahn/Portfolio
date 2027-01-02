#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "GameClientSubsystem.h"
#include "NearbyActors.h"
#include "NearbyCharacter.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Animation/AnimationAsset.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/PlayerController.h"
#include "Widgets/Input/SButton.h"
#include "HealthWidgetTest.h"
#include "NearbyMonster.h"
#include "Components/WidgetComponent.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Layout/ArrangedChildren.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/ScopeExit.h"
#include "UnrealClient.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SWindow.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	SWidget* FindHealthWidget(SWidget& widget, FName tag)
	{
		if (!widget.GetVisibility().IsVisible() || widget.GetRenderOpacity() <= 0.f)
		{
			return nullptr;
		}
		if (widget.GetTag() == tag)
		{
			return &widget;
		}
		auto* pChildren = widget.GetChildren();
		for (int32 i = 0; pChildren && i < pChildren->Num(); ++i)
		{
			if (auto* pFound = FindHealthWidget(*pChildren->GetChildAt(i), tag))
			{
				return pFound;
			}
		}
		return nullptr;
	}

	// 액터의 체력 변수 대신 실제 이름표와 표시 중인 피해 숫자를 읽는다.
	FString ReadHealthWidget(SWidget* pRoot, FName tag)
	{
		auto* pLabel = pRoot ? FindHealthWidget(*pRoot, tag) : nullptr;
		FString result = TEXT("-");
		if (pLabel && pLabel->GetType() == TEXT("STextBlock"))
		{
			result = static_cast<STextBlock*>(pLabel)->GetText().ToString();
		}
		auto* pRows = pRoot ? FindHealthWidget(*pRoot, TEXT("DamageRows")) : nullptr;
		if (!pRows)
		{
			return result;
		}
		// 헤드리스 월드에서도 Slate의 배치 규칙으로 대기 중인 행과 크기가 없는 행을 제외한다.
		pRows->SlatePrepass(1.f);
		const auto geometry = FGeometry::MakeRoot(pRows->GetDesiredSize(), FSlateLayoutTransform());
		FArrangedChildren rows(EVisibility::Visible);
		pRows->ArrangeChildren(geometry, rows);
		for (int32 i = 0; i < rows.Num(); ++i)
		{
			const auto& row = rows[i];
			const auto size = row.Geometry.GetLocalSize();
			if (size.X > 0 && size.Y > 0 && row.Widget->GetRenderOpacity() > 0.f && row.Widget->GetType() == TEXT("STextBlock"))
			{
				result += TEXT(":") + StaticCastSharedRef<STextBlock>(row.Widget)->GetText().ToString();
			}
		}
		return result;
	}

	template<typename TActor>
	FString ReadOverhead(UWorld* pWorld, FName tag)
	{
		FString result;
		for (TActorIterator<TActor> it(pWorld); it; ++it)
		{
			auto* pWidget = it->template FindComponentByClass<UWidgetComponent>();
			if (!it->IsHidden() && pWidget && pWidget->IsVisible())
			{
				result += ReadHealthWidget(pWidget->GetSlateWidget().Get(), tag);
			}
		}
		return result;
	}

	// 두 경계 캐릭터가 이동 중으로 함께 스폰된 틱에 본인도 출발시킨다.
	void SampleNameplateMove(UWorld& world, bool& hasStarted, FString& outSample)
	{
		int32 count = 0;
		double frontXCm = 0.;
		double backXCm = 0.;
		for (TActorIterator<ANearbyCharacter> it(&world); it; ++it)
		{
			++count;
			const double xCm = it->GetActorLocation().X;
			frontXCm = FMath::Max(frontXCm, xCm);
			backXCm = FMath::Min(backXCm, xCm);
		}
		if (count != 51)
		{
			return;
		}
		auto* pSession = world.GetGameInstance()->GetSubsystem<UGameClientSubsystem>();
		if (!hasStarted)
		{
			hasStarted = pSession->StartSelfMove(&world, 180., 0., false);
		}
		FVector2D positionCm;
		FVector2D velocityCmPerSecond;
		if (pSession->GetSelfMotion(&world, positionCm.X, positionCm.Y, velocityCmPerSecond.X, velocityCmPerSecond.Y))
		{
			outSample.Appendf(TEXT("|%.3f|%.3f|%.3f"), positionCm.X, frontXCm, backXCm);
		}
	}

	void AppendPose(AActor* pActor, FString& outSample)
	{
		auto* pMesh = pActor ? pActor->FindComponentByClass<USkeletalMeshComponent>() : nullptr;
		auto* pNode = pMesh ? pMesh->GetSingleNodeInstance() : nullptr;
		if (!pNode)
		{
			outSample += TEXT("|none|0|0|0");
			return;
		}
		const double headZCm = pMesh->GetSocketLocation(TEXT("head")).Z;
		const double pelvisZCm = pMesh->GetSocketLocation(TEXT("pelvis")).Z;
		outSample.Appendf(TEXT("|%s|%.3f|%.1f|%.1f"), *GetNameSafe(pNode->GetCurrentAsset()), pNode->GetCurrentTime(), headZCm, pelvisZCm);
	}
	void SampleRevive(UWorld& world, SWindow* pWindow, const FString& path, FString& outSample)
	{
		auto* pController = world.GetFirstPlayerController();
		APawn* pSelf = pController ? pController->GetPawn() : nullptr;
		TActorIterator<ANearbyCharacter> peer(&world);
		AppendPose(pSelf, outSample);
		AppendPose(peer ? *peer : nullptr, outSample);
		const FVector positionCm = pSelf ? pSelf->GetActorLocation() : FVector::ZeroVector;
		auto* pViewport = world.GetGameViewport();
		const bool isInputBlocked = !pController || pController->IsMoveInputIgnored() || !pViewport || pViewport->IgnoreInput();
		outSample.Appendf(TEXT("|%.1f|%.1f|%d"), positionCm.X, positionCm.Y, isInputBlocked);
		auto* pPanel = pWindow ? FindHealthWidget(*pWindow, TEXT("RevivePanel")) : nullptr;
		if (!pPanel)
		{
			outSample += TEXT("|0|0|||");
			return;
		}
		auto* pHere = static_cast<SButton*>(FindHealthWidget(*pPanel, TEXT("ReviveHere")));
		auto* pTown = static_cast<SButton*>(FindHealthWidget(*pPanel, TEXT("ReviveTown")));
		outSample.Appendf(TEXT("|%d|%d"), pHere && pHere->IsEnabled(), pTown && pTown->IsEnabled());
		for (const TCHAR* pTag : {TEXT("ReviveStatus"), TEXT("ReviveHereText"), TEXT("ReviveTownText")})
		{
			auto* pLabel = static_cast<STextBlock*>(FindHealthWidget(*pPanel, pTag));
			outSample += TEXT("|");
			if (pLabel)
			{
				outSample += pLabel->GetText().ToString();
			}
		}
		// TCP 시험이 확인한 단계에서만 실제 버튼의 클릭 처리를 실행한다.
		for (auto* pButton : {pHere, pTown})
		{
			if (pButton && pButton->IsEnabled())
			{
				const FString permit = path + TEXT(".") + pButton->GetTag().ToString();
				if (IFileManager::Get().FileExists(*permit) && IFileManager::Get().Delete(*permit, true))
				{
					// SimulateClick만으로는 마우스를 누를 때 일어나는 키보드 포커스 이동을 재현하지 못한다.
					FSlateApplication::Get().SetKeyboardFocus(pButton->AsShared(), EFocusCause::Mouse);
					pButton->SimulateClick();
				}
			}
		}
	}

	void ObserveHealth(UWorld* pWorld)
	{
		FString path;
		if (!pWorld || !pWorld->IsGameWorld() || !FParse::Value(FCommandLine::Get(), TEXT("abslog="), path))
		{
			return;
		}
		auto* pInstance = pWorld->GetGameInstance();
		const bool shouldCapture = FParse::Param(FCommandLine::Get(), TEXT("HealthShots"));
		const bool checkRevive = FParse::Param(FCommandLine::Get(), TEXT("ReviveWire"));
		const bool shouldMove = FParse::Param(FCommandLine::Get(), TEXT("NameplateMove"));
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(pInstance,
			[pInstance, path, shouldCapture, shouldMove, checkRevive, hasStarted = false](float) mutable
			{
				auto* pCurrent = pInstance->GetWorld();
				if (!pCurrent || !pCurrent->HasBegunPlay() || !pCurrent->URL.HasOption(TEXT("MMOEntry=")))
				{
					return true;
				}
				auto* pView = pCurrent->GetGameViewport();
				const auto window = pView ? pView->GetWindow() : nullptr;
				auto* pPanel = window ? FindHealthWidget(*window, TEXT("CombatPanel")) : nullptr;
				const double seconds = pCurrent->GetTimeSeconds();
				FString sample = FString::Printf(TEXT("%.6f|%s|%s|%s"), seconds, *ReadHealthWidget(pPanel, TEXT("SelfHp")),
					*ReadOverhead<ANearbyCharacter>(pCurrent, TEXT("CharacterHp")),
					*ReadOverhead<ANearbyMonster>(pCurrent, TEXT("MonsterHp")));
				if (checkRevive)
				{
					SampleRevive(*pCurrent, window.Get(), path, sample);
				}
				if (shouldMove)
				{
					SampleNameplateMove(*pCurrent, hasStarted, sample);
				}
				sample += TEXT("\n");
				if (shouldCapture && !FScreenshotRequest::IsScreenshotRequested())
				{
					FScreenshotRequest::RequestScreenshot(path + FString::Printf(TEXT("-%.3f.png"), seconds), true, false);
				}
				return FFileHelper::SaveStringToFile(sample, *(path + TEXT(".health")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM,
					&IFileManager::Get(), FILEWRITE_Append | FILEWRITE_AllowRead);
			}));
	}

	FAutoConsoleCommandWithWorld g_healthDisplay(TEXT("MMO.Test.Health"), TEXT("체력바와 피해 숫자 관찰"),
		FConsoleCommandWithWorldDelegate::CreateStatic(&ObserveHealth));
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(CHealthRowsTest, "MMO.GameClient.HealthRows",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool CHealthRowsTest::RunTest(const FString&)
{
	const auto label = SNew(STextBlock).Tag(TEXT("SelfHp")).Text(FText::FromString(TEXT("83/180")));
	const auto rows = SNew(SVerticalBox).Tag(TEXT("DamageRows"))
		+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(FText::AsNumber(35))];
	const auto wrapper = SNew(SBox)[rows];
	const auto root = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[label]
		+ SVerticalBox::Slot().AutoHeight()[wrapper];
	TestEqual(TEXT("표시 중인 피해"), ReadHealthWidget(&root.Get(), TEXT("SelfHp")), FString(TEXT("83/180:35")));
	wrapper->SetVisibility(EVisibility::Hidden);
	TestEqual(TEXT("상위 위젯 숨김"), ReadHealthWidget(&root.Get(), TEXT("SelfHp")), FString(TEXT("83/180")));
	wrapper->SetVisibility(EVisibility::HitTestInvisible);
	rows->SetVisibility(EVisibility::Collapsed);
	TestEqual(TEXT("숫자 목록 접힘"), ReadHealthWidget(&root.Get(), TEXT("SelfHp")), FString(TEXT("83/180")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(CNearbyNameplatesTest, "MMO.GameClient.NearbyNameplates",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool CNearbyNameplatesTest::RunTest(const FString&)
{
	auto* pWorld = UWorld::CreateWorld(EWorldType::Game, false);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(pWorld);
	ON_SCOPE_EXIT
	{
		GEngine->DestroyWorldContext(pWorld);
		pWorld->DestroyWorld(false);
	};
	FNearbyActors nearby(*pWorld);
	constexpr uint64 kFarId = 0x200000007ULL;
	constexpr uint64 kEdgeId = 0x100000007ULL;
	// 가장 먼 캐릭터를 먼저 넣고 하위 32비트가 같은 두 캐릭터를 경계에 둔다.
	nearby.Spawn(kFarId, -600, 0, TEXT("Far"), 90, 100);
	TActorIterator<ANearbyCharacter> first(pWorld);
	if (!first)
	{
		AddError(TEXT("첫 캐릭터가 없습니다."));
		return false;
	}
	auto* pFar = *first;
	auto* pWidget = pFar->FindComponentByClass<UWidgetComponent>();
	if (!TestNotNull(TEXT("머리 위 위젯"), pWidget))
	{
		return false;
	}
	for (int32 i = 1; i <= 49; ++i)
	{
		nearby.Spawn(i + 100, i, 0, TEXT("Near"), 70, 100);
	}
	nearby.Move(kFarId, -500, 0, false, 0, 0);
	nearby.UpdateCharacterNameplates(FVector::ZeroVector);
	TestTrue(TEXT("50명은 전부 표시"), pWidget->IsVisible());
	// 500cm에 보이던 이름표는 450cm로 비교한다. 새로 스폰된 캐릭터에는 여유를 주지 않는다.
	nearby.Spawn(kEdgeId, 480, 0, TEXT("Edge"), 80, 100);
	nearby.UpdateCharacterNameplates(FVector::ZeroVector);
	TestTrue(TEXT("480cm 신규 스폰에도 500cm 이름표 유지"), pWidget->IsVisible());
	nearby.Move(kEdgeId, 451, 0, false, 0, 0);
	nearby.UpdateCharacterNameplates(FVector::ZeroVector);
	TestTrue(TEXT("451cm에서도 기존 이름표 유지"), pWidget->IsVisible());
	nearby.Move(kEdgeId, 440, 0, false, 0, 0);
	nearby.UpdateCharacterNameplates(FVector::ZeroVector);
	TestFalse(TEXT("440cm에서는 교체하고 밀려난 위젯 제외"), pWidget->IsVisible());
	TestFalse(TEXT("캐릭터 자체는 유지"), pFar->IsHidden());
	const FName hpTag(TEXT("CharacterHp"));
	int32 visibleCount = 0;
	for (TActorIterator<ANearbyCharacter> it(pWorld); it; ++it)
	{
		auto* pOverhead = it->FindComponentByClass<UWidgetComponent>();
		if (pOverhead && pOverhead->IsVisible() && ReadNearbyName(**it) != TEXT("!missing"))
		{
			++visibleCount;
		}
	}
	TestEqual(TEXT("50명만 표시"), visibleCount, 50);
	// 이제 Edge가 표시 중이다. 보정한 거리가 450cm로 같으면 ID가 작은 Edge가 남는다.
	nearby.Move(kEdgeId, 300, 400, false, 0, 0);
	nearby.Move(kFarId, -450, 0, false, 0, 0);
	nearby.UpdateCharacterNameplates(FVector::ZeroVector);
	TestFalse(TEXT("보정 거리 동률은 64비트 ID로 구분"), pWidget->IsVisible());

	nearby.SkillHit(1, 100001, kFarId, 11, 79);
	nearby.UpdateCharacterNameplates(FVector::ZeroVector);
	auto* pRoot = pWidget->GetSlateWidget().Get();
	if (!TestNotNull(TEXT("이름표 위젯"), pRoot))
	{
		return false;
	}
	TestTrue(TEXT("멀리서 맞으면 숫자만 표시"), pWidget->IsVisible());
	TestNull(TEXT("이름은 계속 숨김"), FindHealthWidget(*pRoot, TEXT("CharacterName")));
	TestEqual(TEXT("숨겨진 이름표 위의 피해"), ReadHealthWidget(pRoot, hpTag), FString(TEXT("-:11")));
	// 숫자만 보이는 컴포넌트를 표시 중인 이름표로 잘못 세면 480cm에서 교체된다.
	nearby.Move(kFarId, -480, 0, false, 0, 0);
	nearby.UpdateCharacterNameplates(FVector::ZeroVector);
	TestEqual(TEXT("피해 숫자에는 거리 보정 없음"), ReadHealthWidget(pRoot, hpTag), FString(TEXT("-:11")));
	nearby.HpChanged(kFarId, 85);
	nearby.UpdateCharacterNameplates(FVector(-400, 0, 0));
	TestEqual(TEXT("본인 이동 후 최신 체력"), ReadHealthWidget(pRoot, hpTag), FString(TEXT("85/100:11")));
	TestEqual(TEXT("본인 이동 후 이름"), ReadNearbyName(*pFar), FString(TEXT("Far")));
	nearby.Move(kFarId, 800, 0, false, 0, 0);
	nearby.UpdateCharacterNameplates(FVector(-400, 0, 0));
	TestNull(TEXT("상대 이동 후 이름표만 숨김"), FindHealthWidget(*pRoot, hpTag));
	pWorld->TimeSeconds += 2.;
	pFar->Tick(2.f);
	nearby.UpdateCharacterNameplates(FVector(-400, 0, 0));
	TestFalse(TEXT("숫자 만료 후 화면 배치에서 제외"), pWidget->IsVisible());
	nearby.Despawn(kEdgeId);
	nearby.UpdateCharacterNameplates(FVector(-400, 0, 0));
	TestTrue(TEXT("50명으로 줄면 다시 표시"), pWidget->IsVisible());
	TestEqual(TEXT("다시 표시된 체력"), ReadHealthWidget(pRoot, hpTag), FString(TEXT("85/100")));

	nearby.Spawn(kEdgeId, 400, 0, TEXT("Edge"), 80, 100);
	nearby.UpdateCharacterNameplates(FVector::ZeroVector);
	nearby.SkillHit(1, 100001, kFarId, 11, 74);
	nearby.UpdateCharacterNameplates(FVector::ZeroVector);
	TestTrue(TEXT("재스폰 직전 피해 숫자 표시"), pWidget->IsVisible());
	nearby.Spawn(kFarId, -380, 0, TEXT("Again"), 90, 100);
	nearby.UpdateCharacterNameplates(FVector::ZeroVector);
	TestFalse(TEXT("같은 액터 재사용 시 이전 피해 위젯의 우선순위 없음"), pWidget->IsVisible());
	return true;
}

FString ReadNearbyName(ANearbyCharacter& character)
{
	auto* pWidget = character.FindComponentByClass<UWidgetComponent>();
	const auto root = pWidget ? pWidget->GetSlateWidget() : nullptr;
	auto* pLabel = root ? FindHealthWidget(*root, TEXT("CharacterName")) : nullptr;
	if (!pLabel || pLabel->GetType() != TEXT("STextBlock"))
	{
		return TEXT("!missing");
	}
	return static_cast<STextBlock*>(pLabel)->GetText().ToString();
}
#endif
