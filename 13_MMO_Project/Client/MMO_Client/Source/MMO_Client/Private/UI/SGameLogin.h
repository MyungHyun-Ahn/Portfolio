#pragma once

#include "Widgets/SCompoundWidget.h"
#include "Brushes/SlateDynamicImageBrush.h"

class SEditableTextBox;
class UGameLoginSubsystem;
template <typename OptionType> class SComboBox;

class SGameLogin final : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SGameLogin) {}
		SLATE_ARGUMENT(TWeakObjectPtr<UGameLoginSubsystem>, Session)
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

private:
	TWeakObjectPtr<UGameLoginSubsystem> Session;
	TSharedPtr<SEditableTextBox> IdField;
	// 서버 목록 행 번호. 이름과 ServerId는 세션 서브시스템에서 다시 읽는다.
	TArray<TSharedPtr<int32>> ServerIndices;
	TSharedPtr<int32> SelectedServer;
	TSharedPtr<FSlateDynamicImageBrush> Backdrop;
	FText InputError;
};
