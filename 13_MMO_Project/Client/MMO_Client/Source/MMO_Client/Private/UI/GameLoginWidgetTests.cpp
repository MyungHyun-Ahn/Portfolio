#include "SGameLogin.h"

#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING
#include "Engine/GameInstance.h"
#include "GameClientSubsystem.h"
#include "Misc/AutomationTest.h"
#include "Layout/Children.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	void FindLoginControls(const TSharedRef<SWidget>& Root, FName Type, TArray<TSharedRef<SWidget>>& Found)
	{
		if (Root->GetType() == Type)
		{
			Found.Add(Root);
			return;
		}
		// 드롭다운(서버, 언어)은 안에 버튼과 글자를 따로 갖고 있어 로그인 버튼·입력칸을 셀 때는 들어가지 않는다.
		if (Root->GetTypeAsString().StartsWith(TEXT("SComboBox")))
		{
			return;
		}
		FChildren* Children = Root->GetChildren();
		for (int32 Index = 0; Index < Children->Num(); ++Index)
		{
			FindLoginControls(Children->GetChildAt(Index), Type, Found);
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGameLoginScreenTest, "MMO.Client.UI.LoginScreen",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FGameLoginScreenTest::RunTest(const FString& Parameters)
{
	auto* Instance = NewObject<UGameInstance>();
	auto* Session = NewObject<UGameClientSubsystem>(Instance);
	auto Screen = SNew(SGameLogin).Session(Session);
	TArray<TSharedRef<SWidget>> Fields, Buttons, Labels;
	FindLoginControls(Screen, TEXT("SEditableTextBox"), Fields);
	FindLoginControls(Screen, TEXT("SButton"), Buttons);
	FindLoginControls(Screen, TEXT("STextBlock"), Labels);
	if (!TestEqual(TEXT("Two inputs"), Fields.Num(), 2) || !TestEqual(TEXT("One login button"), Buttons.Num(), 1)) return false;
	auto Id = StaticCastSharedRef<SEditableTextBox>(Fields[0]);
	TestTrue(TEXT("Initial focus is the ID"), Screen->InitialFocus() == Fields[0]);
	TestTrue(TEXT("Password is masked"), StaticCastSharedRef<SEditableTextBox>(Fields[1])->IsPassword());
	// 유효하지 않은 입력만 사용한다. 실제 연결이나 시험용 승인 분기를 만들지 않는다.
	for (const TCHAR* Value : { TEXT(""), TEXT(" "), TEXT("12-3"), TEXT("１２３"), TEXT("BOT 1"), TEXT("123456789012345678901") })
	{
		Id->SetText(FText::FromString(Value));
		StaticCastSharedRef<SButton>(Buttons[0])->SimulateClick();
		Screen->SlatePrepass(1.0f);
		TestTrue(TEXT("Rejected before starting a connection"), Session->GetSessionPhase() == EGameSessionPhase::Idle);
		const bool bShowsError = Labels.ContainsByPredicate([](const TSharedRef<SWidget>& Widget)
		{
			return StaticCastSharedRef<STextBlock>(Widget)->GetText().EqualTo(UGameClientSubsystem::GetText(EMMOUiString::LoginInvalidAccountId));
		});
		TestTrue(TEXT("Inline validation explains the error"), bShowsError);
	}
	// 언어를 바꾸면 String 표의 그 언어 열을 쓴다. 서버 이름(2001)은 두 언어가 다르다.
	const EMMOLanguage Original = UGameClientSubsystem::GetLanguage();
	uint32 ServerId = 0;
	FString Name;
	UGameClientSubsystem::SetLanguage(EMMOLanguage::English);
	TestTrue(TEXT("English server name"), Session->GetServer(0, ServerId, Name) && Name == TEXT("Local"));
	TestTrue(TEXT("English language name"), UGameClientSubsystem::GetText(EMMOUiString::LanguageKorean).ToString() == TEXT("한국어"));
	TestTrue(TEXT("English label"), UGameClientSubsystem::GetText(EMMOUiString::LoginLanguageLabel).ToString() == TEXT("LANGUAGE"));
	UGameClientSubsystem::SetLanguage(EMMOLanguage::Korean);
	TestTrue(TEXT("Korean server name"), Session->GetServer(0, ServerId, Name) && Name == TEXT("로컬"));
	TestTrue(TEXT("Korean label"), UGameClientSubsystem::GetText(EMMOUiString::LoginLanguageLabel).ToString() == TEXT("언어"));
	// 게임 제목은 고유 이름이라 번역하지 않는다.
	TestTrue(TEXT("Title is not translated"), UGameClientSubsystem::GetText(EMMOUiString::LoginTitle).ToString() == TEXT("Ashen Gate"));
	UGameClientSubsystem::SetLanguage(Original);
	return true;
}
#endif
