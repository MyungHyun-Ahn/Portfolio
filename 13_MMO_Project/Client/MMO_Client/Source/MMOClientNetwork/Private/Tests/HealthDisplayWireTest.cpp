#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "NearbyCharacter.h"
#include "HealthWidgetTest.h"
#include "NearbyMonster.h"
#include "Components/WidgetComponent.h"
#include "Containers/Ticker.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Layout/ArrangedChildren.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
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
		if (!pLabel || pLabel->GetType() != TEXT("STextBlock"))
		{
			return TEXT("-");
		}
		FString result = static_cast<STextBlock*>(pLabel)->GetText().ToString();
		auto* pRows = FindHealthWidget(*pRoot, TEXT("DamageRows"));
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

	void ObserveHealth(UWorld* pWorld)
	{
		FString path;
		if (!pWorld || !pWorld->IsGameWorld() || !FParse::Value(FCommandLine::Get(), TEXT("abslog="), path))
		{
			return;
		}
		auto* pInstance = pWorld->GetGameInstance();
		const bool shouldCapture = FParse::Param(FCommandLine::Get(), TEXT("HealthShots"));
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(pInstance,
			[pInstance, path, shouldCapture](float)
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
				const FString sample = FString::Printf(TEXT("%.6f|%s|%s|%s\n"), seconds, *ReadHealthWidget(pPanel, TEXT("SelfHp")),
					*ReadOverhead<ANearbyCharacter>(pCurrent, TEXT("CharacterHp")),
					*ReadOverhead<ANearbyMonster>(pCurrent, TEXT("MonsterHp")));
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
