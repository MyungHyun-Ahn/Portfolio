#pragma once

#include "CoreMinimal.h"

// 화면에 고정으로 쓰는 문자열의 키다. 글자는 Localization.xlsx의 String 표에 언어별로 있다(시스템·UI 대역).
// 값은 그 표의 StringId와 같아야 한다. 게임 데이터를 로드할 때 First~Last가 모두 있는지 확인하므로 값은 연속으로 둔다.
enum class EMMOUiString : uint32
{
	// 1000대: 로그인 화면과 개발용 화면
	LoginChapter = 1001,
	LoginTitle,
	LoginAccountIdLabel,
	LoginAccountIdHint,
	LoginPasswordLabel,
	LoginPasswordHint,
	LoginServerLabel,
	LoginSubmit,
	LoginNoServer,
	LoginInvalidAccountId,
	LoginChooseServer,
	LoginStartFailed,
	LoginServiceUnavailable,
	LoginConnecting,
	LoginWaiting,
	LoginRejected,
	LoginNoResponse,
	LoginLanguageLabel,
	LanguageKorean,
	LanguageEnglish,
	// 개발용 맵 이동 패널
	DebugMapMoveHint,
	DebugMapMoveSubmit,

	First = LoginChapter,
	Last = DebugMapMoveSubmit
};

// 표시 문자열의 언어다. 값은 게임 데이터 Language enum과 같다.
enum class EMMOLanguage : uint8
{
	Korean = 1,
	English = 2
};
