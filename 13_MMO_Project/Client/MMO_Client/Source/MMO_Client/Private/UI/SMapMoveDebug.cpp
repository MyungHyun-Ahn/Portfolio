#include "SMapMoveDebug.h"
#include "MMOGameFonts.h"
#include "GameClientSubsystem.h"
#include "Framework/Application/SlateApplication.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

void SMapMoveDebug::Construct(const FArguments& Args)
{
	OnRequested = Args._OnRequested;
	// 바깥 상자는 화면 전체를 덮지만 입력을 가로채지 않는다. 안쪽 패널만 클릭을 받는다.
	SetVisibility(EVisibility::SelfHitTestInvisible);
	ChildSlot.HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(16)
	[
		SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(0, 0, 0, 0.6f)).Padding(8)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(90)
				[
					SAssignNew(MapIdBox, SEditableTextBox).Font(MMOGameFonts::UI(12))
					.HintText_Lambda([] { return UGameClientSubsystem::GetText(EMMOUiString::DebugMapMoveHint); })
					.OnTextCommitted_Lambda([this](const FText&, ETextCommit::Type Commit)
					{
						if (Commit == ETextCommit::OnEnter) Submit();
					})
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(6, 0, 0, 0).VAlign(VAlign_Center)
			[
				SNew(SButton).OnClicked(this, &SMapMoveDebug::Submit)
				[
					SNew(STextBlock).Font(MMOGameFonts::UI(12)).Text_Lambda([] { return UGameClientSubsystem::GetText(EMMOUiString::DebugMapMoveSubmit); })
				]
			]
		]
	];
}

FReply SMapMoveDebug::Submit()
{
	// 숫자만 받는다. 1부터 uint32 최댓값까지만 보낸다. 넘치는 값은 Strtoui64가 최댓값으로 돌려주므로 범위 검사에 걸린다.
	const FString Text = MapIdBox->GetText().ToString().TrimStartAndEnd();
	bool bDigitsOnly = !Text.IsEmpty();
	for (const TCHAR Char : Text)
	{
		bDigitsOnly = bDigitsOnly && FChar::IsDigit(Char);
	}
	const uint64 MapId = bDigitsOnly ? FCString::Strtoui64(*Text, nullptr, 10) : 0;
	if (MapId >= 1 && MapId <= MAX_uint32)
	{
		OnRequested.ExecuteIfBound(static_cast<uint32>(MapId));
	}
	MapIdBox->SetText(FText::GetEmpty());
	FSlateApplication::Get().SetAllUserFocusToGameViewport();
	return FReply::Handled();
}
