#pragma once

#include "CoreMinimal.h"
#include <cstdint>
#include "GameDataEnums.h"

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

	// 1023~1026은 공용 클라이언트가 전달하는 스킬 거절 사유다.
	DeathTitle = 1027,
	ReviveHere,
	ReviveTown,
	ReviveTownDelay,
	AutoReviveDelay,
	RevivePending,

	First = LoginChapter,
	Last = RevivePending
};

using EMMOLanguage = GameData::Language;
