#include "MMOGameDataCsv.h"
#include "Misc/FileHelper.h"

namespace MMOGameDataCsv
{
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

	bool LoadColumns(const FString& Path, const TArray<FString>& Columns, TArray<TArray<FString>>& OutRows)
	{
		TArray<FString> Lines;
		if (!LoadLines(Path, Lines))
		{
			return false;
		}
		TArray<int32> Indices;
		for (const FString& Line : Lines)
		{
			TArray<FString> Cells;
			Line.ParseIntoArray(Cells, TEXT(","), false);
			if (Line.StartsWith(TEXT("#Field,")))
			{
				for (const FString& Column : Columns)
				{
					Indices.Add(Cells.IndexOfByKey(Column));
				}
			}
			else if (!Line.StartsWith(TEXT("#")) && !Line.IsEmpty())
			{
				TArray<FString>& Row = OutRows.AddDefaulted_GetRef();
				for (const int32 Index : Indices)
				{
					if (!Cells.IsValidIndex(Index))
					{
						return false;
					}
					Row.Add(Cells[Index]);
				}
			}
		}
		return Indices.Num() == Columns.Num() && !OutRows.IsEmpty();
	}
}
