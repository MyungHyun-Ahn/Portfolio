#include "MMOExportPlacementCommandlet.h"
#include "Components/SceneComponent.h"
#include "Placement/MMOPlacedObject.h"
#include "Placement/MMOSpawnerActor.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UObject/Package.h"

namespace
{
	// 레벨 하나가 가질 수 있는 배치물 수. PlacementId = MapId × 100000 + 순번(1..99999).
	constexpr uint64 PlacementIdsPerMap = 100000;
	const TCHAR* const PlacementFields = TEXT("#Field,PlacementId,MapId,PlacementType,XCm,YCm");
	const TCHAR* const SpawnerPlacementFields = TEXT("#Field,PlacementId,SpawnerId,RadiusCm");

	int32 Fail(const FString& Reason)
	{
		UE_LOG(LogTemp, Error, TEXT("event=placement_export_failed reason=%s | 배치를 내보내지 못했습니다. 파일은 바꾸지 않았습니다."), *Reason);
		return 1;
	}

	// 게임 데이터 CSV는 BOM 없는 UTF-8이다.
	bool LoadLines(const FString& Path, TArray<FString>& OutLines)
	{
		TArray<uint8> Bytes;
		if (!FFileHelper::LoadFileToArray(Bytes, *Path))
		{
			return false;
		}
		const FUTF8ToTCHAR Text(reinterpret_cast<const ANSICHAR*>(Bytes.GetData()), Bytes.Num());
		FString(Text.Length(), Text.Get()).ParseIntoArrayLines(OutLines, false);
		return true;
	}

	// 머리글(# 줄)만 남긴다. 열 구성이 이 코드가 쓰는 것과 다르면 false다.
	bool LoadHeader(const FString& Path, const TCHAR* Fields, TArray<FString>& OutLines)
	{
		TArray<FString> Lines;
		if (!LoadLines(Path, Lines))
		{
			return false;
		}
		for (const FString& Line : Lines)
		{
			if (Line.StartsWith(TEXT("#")))
			{
				OutLines.Add(Line);
			}
		}
		return !OutLines.IsEmpty() && OutLines.Last() == Fields;
	}

	bool SaveLines(const FString& Path, const TArray<FString>& Lines)
	{
		return FFileHelper::SaveStringToFile(FString::Join(Lines, TEXT("\r\n")) + TEXT("\r\n"), *Path,
			FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	}

	// Map.csv에서 (MapId, 레벨 패키지 경로)를 읽는다.
	bool LoadMaps(const FString& Path, TArray<TPair<uint32, FString>>& OutMaps)
	{
		TArray<FString> Lines;
		if (!LoadLines(Path, Lines))
		{
			return false;
		}
		int32 MapIdColumn = INDEX_NONE;
		int32 LevelColumn = INDEX_NONE;
		for (const FString& Line : Lines)
		{
			TArray<FString> Cells;
			Line.ParseIntoArray(Cells, TEXT(","), false);
			if (Line.StartsWith(TEXT("#Field,")))
			{
				MapIdColumn = Cells.IndexOfByKey(TEXT("MapId"));
				LevelColumn = Cells.IndexOfByKey(TEXT("LevelAssetPath"));
			}
			else if (!Line.StartsWith(TEXT("#")) && !Line.IsEmpty())
			{
				uint32 MapId = 0;
				if (!Cells.IsValidIndex(MapIdColumn) || !Cells.IsValidIndex(LevelColumn) ||
					!LexTryParseString(MapId, *Cells[MapIdColumn]) || MapId == 0 || Cells[LevelColumn].IsEmpty())
				{
					return false;
				}
				OutMaps.Emplace(MapId, Cells[LevelColumn]);
			}
		}
		return !OutMaps.IsEmpty();
	}
}

int32 UMMOExportPlacementCommandlet::Main(const FString& Params)
{
	FString CsvDir;
	if (!FParse::Value(*Params, TEXT("CsvDir="), CsvDir))
	{
		CsvDir = FPaths::Combine(FPaths::ProjectDir(), TEXT("../../GameData/Csv"));
	}
	CsvDir = FPaths::ConvertRelativePathToFull(CsvDir);
	const FString PlacementPath = FPaths::Combine(CsvDir, TEXT("MapPlacement.csv"));
	const FString SpawnerPlacementPath = FPaths::Combine(CsvDir, TEXT("MapSpawnerPlacement.csv"));

	TArray<TPair<uint32, FString>> Maps;
	TArray<FString> PlacementLines;
	TArray<FString> SpawnerPlacementLines;
	if (!LoadMaps(FPaths::Combine(CsvDir, TEXT("Map.csv")), Maps))
	{
		return Fail(TEXT("map_csv_invalid"));
	}
	if (!LoadHeader(PlacementPath, PlacementFields, PlacementLines) ||
		!LoadHeader(SpawnerPlacementPath, SpawnerPlacementFields, SpawnerPlacementLines))
	{
		return Fail(TEXT("placement_csv_header_mismatch"));
	}
	Maps.Sort([](const TPair<uint32, FString>& A, const TPair<uint32, FString>& B) { return A.Key < B.Key; });

	TSet<FString> Levels;
	for (const auto& Map : Maps)
	{
		const uint32 MapId = Map.Key;
		const FString& LevelPath = Map.Value;
		// 배치물이 있는 레벨은 맵 하나만 쓴다. 두 맵이 같은 레벨을 쓰면 같은 배치가 두 번 나간다.
		bool bAlreadyUsed = false;
		Levels.Add(LevelPath, &bAlreadyUsed);
		if (bAlreadyUsed)
		{
			return Fail(FString::Printf(TEXT("level_shared map=%u level=%s"), MapId, *LevelPath));
		}
		UPackage* Package = FPackageName::DoesPackageExist(LevelPath) ? LoadPackage(nullptr, *LevelPath, LOAD_None) : nullptr;
		UWorld* World = Package ? UWorld::FindWorldInPackage(Package) : nullptr;
		if (!World || !World->PersistentLevel)
		{
			return Fail(FString::Printf(TEXT("level_missing map=%u level=%s"), MapId, *LevelPath));
		}
		// 액터를 레벨 파일 밖에 따로 저장하는 레벨(One File Per Actor)은 여기서 액터가 보이지 않는다.
		if (World->PersistentLevel->IsUsingExternalActors())
		{
			return Fail(FString::Printf(TEXT("level_uses_external_actors map=%u level=%s"), MapId, *LevelPath));
		}

		TArray<const AMMOPlacedObject*> Placed;
		for (const AActor* Actor : World->PersistentLevel->Actors)
		{
			if (const auto* Object = Cast<AMMOPlacedObject>(Actor))
			{
				Placed.Add(Object);
			}
		}
		// 이름순으로 번호를 매긴다. 같은 레벨을 다시 내보내면 같은 결과가 나온다.
		Placed.Sort([](const AMMOPlacedObject& A, const AMMOPlacedObject& B) { return A.GetName() < B.GetName(); });
		if (Placed.Num() >= PlacementIdsPerMap || (MapId + 1) * PlacementIdsPerMap - 1 > MAX_uint32)
		{
			return Fail(FString::Printf(TEXT("placement_id_out_of_range map=%u count=%d"), MapId, Placed.Num()));
		}
		for (int32 Index = 0; Index < Placed.Num(); ++Index)
		{
			const AMMOPlacedObject& Object = *Placed[Index];
			const uint64 PlacementId = MapId * PlacementIdsPerMap + Index + 1;
			// 레벨을 패키지로만 읽어 컴포넌트가 월드에 등록되지 않았으므로 월드 좌표가 계산돼 있지 않다. 저장된 루트의 상대 좌표를 읽는다.
			// 다른 액터에 붙인 배치물은 상대 좌표가 월드 좌표와 달라서 받지 않는다.
			const USceneComponent* Root = Object.GetRootComponent();
			if (!Root || Root->GetAttachParent())
			{
				return Fail(FString::Printf(TEXT("placement_attached map=%u actor=%s"), MapId, *Object.GetName()));
			}
			const FVector Location = Root->GetRelativeLocation();
			const auto* Spawner = Cast<AMMOSpawnerActor>(&Object);
			if (!Spawner)
			{
				return Fail(FString::Printf(TEXT("placement_type_unsupported map=%u actor=%s class=%s"), MapId, *Object.GetName(),
					*Object.GetClass()->GetName()));
			}
			PlacementLines.Add(FString::Printf(TEXT(",%llu,%u,Spawner,%d,%d"), PlacementId, MapId, FMath::RoundToInt32(Location.X),
				FMath::RoundToInt32(Location.Y)));
			SpawnerPlacementLines.Add(FString::Printf(TEXT(",%llu,%u,%u"), PlacementId, Spawner->GetSpawnerId(), Spawner->GetRadiusCm()));
			UE_LOG(LogTemp, Display, TEXT("event=placement_exported placement_id=%llu map=%u actor=%s x_cm=%d y_cm=%d"), PlacementId, MapId,
				*Object.GetName(), FMath::RoundToInt32(Location.X), FMath::RoundToInt32(Location.Y));
		}
		UE_LOG(LogTemp, Display, TEXT("event=placement_level_read map=%u level=%s count=%d"), MapId, *LevelPath, Placed.Num());
	}

	if (!SaveLines(PlacementPath, PlacementLines) || !SaveLines(SpawnerPlacementPath, SpawnerPlacementLines))
	{
		UE_LOG(LogTemp, Error, TEXT("event=placement_export_failed reason=write_failed dir=%s | 배치 CSV를 쓰지 못했습니다."), *CsvDir);
		return 1;
	}
	UE_LOG(LogTemp, Display, TEXT("event=placement_export_done dir=%s | 배치 CSV를 썼습니다. 게임 데이터 생성기를 돌려야 서버에 반영됩니다."),
		*CsvDir);
	return 0;
}
