#include "SGameLogin.h"
#include "MMOGameFonts.h"
#include "GameClientSubsystem.h"
#include "Misc/Paths.h"
#include "Algo/AllOf.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SComboBox.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	const FLinearColor Brass = FLinearColor(FColor(226, 185, 133));
	const FLinearColor Ivory = FLinearColor(FColor(250, 237, 213));

	// 화면 글자는 코드에 쓰지 않고 String 표에서 현재 언어로 찾는다. 위젯은 속성으로 물려 두어 언어를 바꾸면 바로 바뀐다.
	FText Text(EMMOUiString Key)
	{
		return UGameClientSubsystem::GetText(Key);
	}

	TSharedRef<STextBlock> Label(EMMOUiString Key, int32 Size, const FLinearColor& Color)
	{
		return SNew(STextBlock).Text_Lambda([Key] { return Text(Key); }).ColorAndOpacity(Color).Font(MMOGameFonts::UI(Size));
	}

	FText LanguageName(EMMOLanguage Language)
	{
		return Text(Language == EMMOLanguage::English ? EMMOUiString::LanguageEnglish : EMMOUiString::LanguageKorean);
	}
}

void SGameLogin::Construct(const FArguments& Args)
{
	Session = Args._Session;
	const int32 ServerCount = Session.IsValid() ? Session->GetServerCount() : 0;
	for (int32 Index = 0; Index < ServerCount; ++Index)
	{
		ServerIndices.Add(MakeShared<int32>(Index));
	}
	SelectedServer = ServerIndices.IsEmpty() ? nullptr : ServerIndices[0];
	const EMMOLanguage CurrentLanguage = UGameClientSubsystem::GetLanguage();
	for (const EMMOLanguage Language : { EMMOLanguage::Korean, EMMOLanguage::English })
	{
		Languages.Add(MakeShared<EMMOLanguage>(Language));
		if (Language == CurrentLanguage) SelectedLanguage = Languages.Last();
	}
	const FString ImagePath = FPaths::ProjectContentDir() / TEXT("Slate/Login/AshenGate.png");
	Backdrop = MakeShared<FSlateDynamicImageBrush>(FName(*ImagePath), FVector2D(1440, 810));
	auto Form = SNew(SVerticalBox);
	Form->AddSlot().AutoHeight()[Label(EMMOUiString::LoginChapter, 11, Brass)];
	Form->AddSlot().AutoHeight().Padding(0, 8, 0, 24)[Label(EMMOUiString::LoginTitle, 36, Ivory)];
	Form->AddSlot().AutoHeight().Padding(0, 0, 0, 7)[Label(EMMOUiString::LoginAccountIdLabel, 10, Brass)];
	Form->AddSlot().AutoHeight()[SAssignNew(IdField, SEditableTextBox).Font(MMOGameFonts::UI(12))
		.HintText_Lambda([] { return Text(EMMOUiString::LoginAccountIdHint); }).Padding(FMargin(10, 8)).IsEnabled(this, &SGameLogin::CanSubmit)
		.OnTextChanged(this, &SGameLogin::OnIdChanged).OnTextCommitted(this, &SGameLogin::OnCommitted)];
	Form->AddSlot().AutoHeight().Padding(0, 16, 0, 7)[Label(EMMOUiString::LoginPasswordLabel, 10, Brass)];
	// 시험 비밀번호는 마스킹만 하고 위젯 바깥으로 읽지 않는다.
	Form->AddSlot().AutoHeight()[SNew(SEditableTextBox).Font(MMOGameFonts::UI(12)).IsPassword(true).HintText_Lambda([] { return Text(EMMOUiString::LoginPasswordHint); })
		.Padding(FMargin(10, 8)).IsEnabled(this, &SGameLogin::CanSubmit)];
	Form->AddSlot().AutoHeight().Padding(0, 16, 0, 7)[Label(EMMOUiString::LoginServerLabel, 10, Brass)];
	Form->AddSlot().AutoHeight()[SNew(SComboBox<TSharedPtr<int32>>).OptionsSource(&ServerIndices).InitiallySelectedItem(SelectedServer)
		.IsEnabled(this, &SGameLogin::CanSubmit)
		.OnSelectionChanged_Lambda([this](TSharedPtr<int32> Item, ESelectInfo::Type) { if (Item) SelectedServer = Item; })
		.OnGenerateWidget_Lambda([this](TSharedPtr<int32> Item)
		{
			return SNew(STextBlock).Font(MMOGameFonts::UI(12)).Text_Lambda([this, Index = Item ? *Item : -1] { return ServerLabel(Index); });
		})
		[SNew(STextBlock).Font(MMOGameFonts::UI(12)).Text(this, &SGameLogin::SelectedServerLabel)]];
	Form->AddSlot().AutoHeight().Padding(0, 16, 0, 7)[Label(EMMOUiString::LoginLanguageLabel, 10, Brass)];
	// 접속 중에도 바꿀 수 있다. 화면 글자만 바뀌고 세션에는 영향이 없다.
	Form->AddSlot().AutoHeight()[SNew(SComboBox<TSharedPtr<EMMOLanguage>>).OptionsSource(&Languages).InitiallySelectedItem(SelectedLanguage)
		.OnSelectionChanged_Lambda([this](TSharedPtr<EMMOLanguage> Item, ESelectInfo::Type)
		{
			if (!Item) return;
			SelectedLanguage = Item;
			UGameClientSubsystem::SetLanguage(*Item);
		})
		.OnGenerateWidget_Lambda([](TSharedPtr<EMMOLanguage> Item)
		{
			return SNew(STextBlock).Font(MMOGameFonts::UI(12)).Text_Lambda([Language = Item ? *Item : EMMOLanguage::Korean] { return LanguageName(Language); });
		})
		[SNew(STextBlock).Font(MMOGameFonts::UI(12)).Text(this, &SGameLogin::SelectedLanguageLabel)]];
	Form->AddSlot().AutoHeight().Padding(0, 22, 0, 9)[SNew(SButton).HAlign(HAlign_Center).ContentPadding(FMargin(12, 9))
		.ButtonColorAndOpacity(FLinearColor(FColor(156, 101, 62))).IsEnabled(this, &SGameLogin::CanSubmit)
		.OnClicked(this, &SGameLogin::Submit)[Label(EMMOUiString::LoginSubmit, 13, Ivory)]];
	Form->AddSlot().AutoHeight()[SNew(STextBlock).Font(MMOGameFonts::UI(12)).Text(this, &SGameLogin::Status).ColorAndOpacity(Ivory).WrapTextAt(290)];

	const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");
	ChildSlot[SNew(SOverlay)
		+ SOverlay::Slot()[SNew(SImage).Image(Backdrop.Get())]
		+ SOverlay::Slot()[SNew(SScaleBox).Stretch(EStretch::ScaleToFit)
		[SNew(SBox).WidthOverride(1152).HeightOverride(648)
		[SNew(SOverlay)
			+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(0, 0, 76, 0)
			[SNew(SBox).WidthOverride(350)[SNew(SBorder).BorderImage(White).BorderBackgroundColor(Brass).Padding(1)
			[SNew(SBorder).BorderImage(White).BorderBackgroundColor(FLinearColor(FColor(29, 28, 39))).Padding(30)[Form]]]]
		]]]];
}

TSharedRef<SWidget> SGameLogin::InitialFocus() const
{
	return IdField.ToSharedRef();
}

bool SGameLogin::CanSubmit() const
{
	if (!Session.IsValid()) return false;
	const auto Phase = Session->GetSessionPhase();
	return Session->HasWorldEntryFailed() || Phase == EGameSessionPhase::Idle || Phase == EGameSessionPhase::Rejected ||
		Phase == EGameSessionPhase::Failed;
}

FText SGameLogin::ServerLabel(int32 Index) const
{
	uint32 ServerId = 0;
	FString Name;
	if (!Session.IsValid() || !Session->GetServer(Index, ServerId, Name)) return Text(EMMOUiString::LoginNoServer);
	return FText::FromString(Name);
}

FText SGameLogin::SelectedServerLabel() const
{
	return ServerLabel(SelectedServer ? *SelectedServer : -1);
}

FText SGameLogin::SelectedLanguageLabel() const
{
	return LanguageName(SelectedLanguage ? *SelectedLanguage : EMMOLanguage::Korean);
}

FReply SGameLogin::Submit()
{
	if (!CanSubmit()) return FReply::Handled();
	const FString Id = IdField->GetText().ToString();
	// 서버·공용 IsValidLoginId와 같은 규칙이다. ASCII 영문 대소문자·숫자·'_'만 허용한다.
	const auto IsLoginIdChar = [](TCHAR C)
	{
		return (C >= TEXT('0') && C <= TEXT('9')) || (C >= TEXT('A') && C <= TEXT('Z')) || (C >= TEXT('a') && C <= TEXT('z')) || C == TEXT('_');
	};
	uint32 ServerId = 0;
	FString ServerName;
	if (Id.IsEmpty() || Id.Len() > 20 || !Algo::AllOf(Id, IsLoginIdChar))
	{
		InputError = EMMOUiString::LoginInvalidAccountId;
	}
	else if (!SelectedServer || !Session->GetServer(*SelectedServer, ServerId, ServerName))
	{
		InputError = EMMOUiString::LoginChooseServer;
	}
	else if (!Session->StartLogin(Id, ServerId))
	{
		InputError = EMMOUiString::LoginStartFailed;
	}
	else
	{
		InputError.Reset();
	}
	return FReply::Handled();
}

void SGameLogin::OnIdChanged(const FText&)
{
	InputError.Reset();
}

void SGameLogin::OnCommitted(const FText& Text, ETextCommit::Type Commit)
{
	if (Commit == ETextCommit::OnEnter) Submit();
}

FText SGameLogin::Status() const
{
	if (!Session.IsValid()) return Text(EMMOUiString::LoginServiceUnavailable);
	if (InputError.IsSet()) return Text(*InputError);
	if (Session->HasWorldEntryFailed()) return Text(EMMOUiString::LoginNoResponse);
	switch (Session->GetSessionPhase())
	{
	case EGameSessionPhase::Connecting: return Text(EMMOUiString::LoginConnecting);
	case EGameSessionPhase::Waiting: return Text(EMMOUiString::LoginWaiting);
	case EGameSessionPhase::Rejected: return Text(EMMOUiString::LoginRejected);
	case EGameSessionPhase::Failed: return Text(EMMOUiString::LoginNoResponse);
	default: return FText::GetEmpty();
	}
}
