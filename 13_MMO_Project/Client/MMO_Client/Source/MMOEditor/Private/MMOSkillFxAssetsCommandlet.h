#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "MMOSkillFxAssetsCommandlet.generated.h"

// Fab 원본으로 스킬 연출 Niagara 에셋을 만든다. 결과는 /Game/Fab 아래라 저장소에 들어가지 않는다(Fab 라이선스).
//   UnrealEditor-Cmd.exe <uproject> -run=MMOSkillFxAssets
// - NS_Q_Slash: User.Lifetime과 User.Color 기본값을 연출 값으로 바꾼다.
// - NS_E_Pierce: NS_E_Lightning을 작업본(NS_E_Pierce_Build)으로 복제해 SM_Pierce 메시 이미터(PierceMesh)를 더하고,
//   검사와 컴파일을 모두 통과하면 기존 NS_E_Pierce를 지우고 작업본을 그 이름으로 바꾼다.
//   메시 이미터는 Effect 표 4행이 액터 전체에 거는 높이·크기·재생 속도를 상쇄해 메시를 바닥 기준, 원래 크기, 표시 시간(0.55초) 동안 보인다.
//   Effect 4행의 그 값을 바꾸면 이 커맨드릿의 상쇄 값도 바꾸고 다시 돌린다.
// - 실패하면 1을 돌려준다. 기존 NS_E_Pierce를 지우기 전의 실패는 아무것도 바꾸지 않는다.
//   저장은 합본 다음 Q 순서이고, 합본 저장이 실패하면 Q는 저장하지 않는다.
UCLASS()
class UMMOSkillFxAssetsCommandlet final : public UCommandlet
{
	GENERATED_BODY()
public:
	virtual int32 Main(const FString& Params) override;
};
