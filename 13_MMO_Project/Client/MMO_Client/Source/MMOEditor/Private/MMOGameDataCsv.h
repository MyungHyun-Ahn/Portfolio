#pragma once

#include "CoreMinimal.h"

// 에디터 커맨드렛이 게임 데이터 CSV(BOM 없는 UTF-8)를 읽는 함수들.
namespace MMOGameDataCsv
{
	bool LoadLines(const FString& Path, TArray<FString>& OutLines);

	// 데이터 행마다 Columns에 적은 열의 값을 그 순서로 읽는다. 없는 열이 있거나 데이터 행이 없으면 false다.
	bool LoadColumns(const FString& Path, const TArray<FString>& Columns, TArray<TArray<FString>>& OutRows);
}
