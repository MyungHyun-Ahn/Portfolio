#pragma once

#include "Widgets/SCompoundWidget.h"
#include "Brushes/SlateDynamicImageBrush.h"
#include "MMOUiString.h"

class SEditableTextBox;
class UGameClientSubsystem;
template <typename OptionType> class SComboBox;

class SGameLogin final : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SGameLogin) {}
		SLATE_ARGUMENT(TWeakObjectPtr<UGameClientSubsystem>, Session)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args);
	TSharedRef<SWidget> InitialFocus() const;

private:
	bool CanSubmit() const;
	FReply Submit();
	void OnIdChanged(const FText& Text);
	void OnCommitted(const FText& Text, ETextCommit::Type Commit);
	FText Status() const;
	FText ServerLabel(int32 Index) const;
	FText SelectedServerLabel() const;
	FText SelectedLanguageLabel() const;

private:
	TWeakObjectPtr<UGameClientSubsystem> Session;
	TSharedPtr<SEditableTextBox> IdField;
	// 서버 목록 행 번호. 이름과 ServerId는 세션 서브시스템에서 다시 읽는다.
	TArray<TSharedPtr<int32>> ServerIndices;
	TSharedPtr<int32> SelectedServer;
	TSharedPtr<FSlateDynamicImageBrush> Backdrop;
	// 언어 목록. 이름은 String 표에서 찾는다.
	TArray<TSharedPtr<EMMOLanguage>> Languages;
	TSharedPtr<EMMOLanguage> SelectedLanguage;
	// 입력 오류는 글자가 아니라 키로 들고 있어 언어를 바꾸면 함께 바뀐다.
	TOptional<EMMOUiString> InputError;
};
