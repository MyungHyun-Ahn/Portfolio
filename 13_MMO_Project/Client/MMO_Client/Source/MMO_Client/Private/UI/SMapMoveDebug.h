#pragma once

#include "CoreMinimal.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"

class SEditableTextBox;

DECLARE_DELEGATE_OneParam(FOnMapMoveRequested, uint32);

// 개발용 패널이다. 화면 오른쪽 아래에서 맵 ID를 입력해 그 맵으로 옮기기를 요청한다.
// 커서 모드(Ctrl)에서 클릭해 입력하고 Enter나 버튼으로 보낸다. 보낸 뒤에는 입력 초점을 게임 화면으로 돌려준다.
class SMapMoveDebug final : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SMapMoveDebug) {}
		SLATE_EVENT(FOnMapMoveRequested, OnRequested)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args);

private:
	FReply Submit();
	FOnMapMoveRequested OnRequested;
	TSharedPtr<SEditableTextBox> MapIdBox;
};
