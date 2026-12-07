#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "MMOExportPlacementCommandlet.generated.h"

// 레벨에 놓인 배치 액터(AMMOPlacedObject 파생)를 서버 배치 CSV로 내보낸다.
//   UnrealEditor-Cmd.exe <uproject> -run=MMOExportPlacement [-CsvDir=<GameData/Csv 경로>]
// - Map.csv의 모든 맵을 돌며 그 맵의 레벨(LevelAssetPath)을 읽는다.
// - PlacementId는 MapId × 100000 + 순번이다. 순번은 레벨마다 액터 이름순으로 1부터 매긴다.
// - MapPlacement.csv와 MapSpawnerPlacement.csv의 머리글(# 줄)은 그대로 두고 데이터 행을 모두 새로 쓴다.
// - 하나라도 실패하면 아무 파일도 쓰지 않고 1을 돌려준다. 내보낸 뒤에는 게임 데이터 생성기를 돌려야 서버에 반영된다.
UCLASS()
class UMMOExportPlacementCommandlet final : public UCommandlet
{
	GENERATED_BODY()
public:
	virtual int32 Main(const FString& Params) override;
};
