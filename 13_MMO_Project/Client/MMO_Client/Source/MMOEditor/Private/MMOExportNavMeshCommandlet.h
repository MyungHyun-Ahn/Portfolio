#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "MMOExportNavMeshCommandlet.generated.h"

// 레벨에 저장된 내비메시를 서버와 클라이언트가 함께 읽는 파일로 내보낸다.
//   UnrealEditor-Cmd.exe <uproject> -run=MMOEditor.MMOExportNavMesh [-CsvDir=<GameData/Csv 경로>] [-OutDir=<GameData/NavMesh 경로>]
// - Map.csv의 모든 맵을 돌며 그 맵의 레벨(LevelAssetPath)에서 폴리곤과 이웃 관계를 꺼내 <MapId>.navmesh로 쓴다.
// - 맵의 스폰 좌표에서 걸어갈 수 있는 폴리곤만 내보낸다. 바위 윗면처럼 올라갈 수 없는 조각은 빠진다.
// - 좌표는 정수 cm다. 같은 내비메시를 다시 내보내면 같은 파일이 나온다.
// - 모든 맵의 검사가 끝난 뒤에 파일을 쓴다. 검사에서 하나라도 실패하면 아무 파일도 쓰지 않고 1을 돌려준다.
// - 파일을 쓰다 실패해도 1을 돌려주지만, 그 전에 쓴 맵의 파일은 이미 바뀌어 있다. 원인을 없애고 다시 내보낸다.
// 파일 형식(리틀 엔디언, 모두 4바이트)
//   머리: 'MNAV', 형식 버전, MapId, 정점 수, 폴리곤 수, 이웃 수
//   정점: X, Y
//   폴리곤: 정점 수, 정점 번호들, 이웃 수, 이웃들(폴리곤 번호, 통행 선분 시작 X, Y, 끝 X, Y)
//   - 정점은 외적이 양수인 방향으로 돈다. 통행 선분의 시작과 끝도 그 폴리곤의 변과 같은 방향이다.
UCLASS()
class UMMOExportNavMeshCommandlet final : public UCommandlet
{
	GENERATED_BODY()
public:
	virtual int32 Main(const FString& Params) override;
};
