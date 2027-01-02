#include "SRevivePanel.h"
#include "GameClientSubsystem.h"
#include "MMOGameFonts.h"
#include "Brushes/SlateColorBrush.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

void SRevivePanel::Construct(const FArguments& args)
{
	const auto* pWhite = FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"));
	const FLinearColor gold(.82f, .52f, .23f);
	const FLinearColor ivory(1.f, .91f, .72f);
	static const FButtonStyle buttonStyle = FButtonStyle()
		.SetNormal(FSlateColorBrush(FLinearColor(.26f, .077f, .045f)))
		.SetHovered(FSlateColorBrush(FLinearColor(.42f, .14f, .063f)))
		.SetPressed(FSlateColorBrush(FLinearColor(.15f, .036f, .022f)))
		.SetDisabled(FSlateColorBrush(FLinearColor(.039f, .037f, .037f)))
		.SetDisabledForeground(FLinearColor(.8f, .8f, .8f));
	// 바닥에 쓰러진 본인을 볼 수 있도록 화면 중앙을 비우고 하단에 선택지를 둔다.
	ChildSlot
	[
		SNew(SBorder).BorderImage(pWhite).BorderBackgroundColor(FLinearColor(.015f, .002f, .004f, .42f))
		.HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(0, 0, 0, 148)
		[
			SNew(SBorder).BorderImage(pWhite).BorderBackgroundColor(gold).Padding(1)
			[SNew(SBorder).BorderImage(pWhite).BorderBackgroundColor(FLinearColor(.021f, .012f, .013f, .97f)).Padding(26, 20)
				[SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
					[SNew(STextBlock).Font(MMOGameFonts::UI(23)).ColorAndOpacity(ivory).Text(this, &SRevivePanel::getTitle)]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 8, 0, 20)
					[SNew(STextBlock).Tag(TEXT("ReviveStatus")).Font(MMOGameFonts::UI(13))
						.ColorAndOpacity(gold).Text(this, &SRevivePanel::getStatus)]
					+ SVerticalBox::Slot().AutoHeight()
					[SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 12, 0)
						[SNew(SBox).WidthOverride(206).HeightOverride(48)
							[SAssignNew(m_spHere, SButton).Tag(TEXT("ReviveHere")).ButtonStyle(&buttonStyle).IsFocusable(false)
								.HAlign(HAlign_Center).VAlign(VAlign_Center).OnClicked(args._OnHere)
								[SNew(STextBlock).Tag(TEXT("ReviveHereText")).Font(MMOGameFonts::UI(14))
									.Text(this, &SRevivePanel::getHereText)]]]
						+ SHorizontalBox::Slot().AutoWidth()
						[SNew(SBox).WidthOverride(206).HeightOverride(48)
							[SAssignNew(m_spTown, SButton).Tag(TEXT("ReviveTown")).ButtonStyle(&buttonStyle).IsFocusable(false)
								.HAlign(HAlign_Center).VAlign(VAlign_Center).OnClicked(args._OnTown)
								[SNew(STextBlock).Tag(TEXT("ReviveTownText")).Font(MMOGameFonts::UI(14))
									.Text(this, &SRevivePanel::getTownText)]]]]]]
		]
	];
}
void SRevivePanel::Update(uint32 townSeconds, uint32 autoSeconds, bool isPending)
{
	m_townSeconds = townSeconds;
	m_autoSeconds = autoSeconds;
	m_isPending = isPending;
	m_spHere->SetEnabled(!isPending);
	m_spTown->SetEnabled(!isPending && townSeconds == 0);
}

FText SRevivePanel::getTitle() const
{
	return UGameClientSubsystem::GetText(EMMOUiString::DeathTitle);
}
FText SRevivePanel::getStatus() const
{
	if (m_isPending)
	{
		return UGameClientSubsystem::GetText(EMMOUiString::RevivePending);
	}
	return FText::Format(UGameClientSubsystem::GetText(EMMOUiString::AutoReviveDelay), m_autoSeconds);
}
FText SRevivePanel::getHereText() const
{
	return UGameClientSubsystem::GetText(EMMOUiString::ReviveHere);
}
FText SRevivePanel::getTownText() const
{
	if (m_townSeconds == 0)
	{
		return UGameClientSubsystem::GetText(EMMOUiString::ReviveTown);
	}
	return FText::Format(UGameClientSubsystem::GetText(EMMOUiString::ReviveTownDelay), m_townSeconds);
}
