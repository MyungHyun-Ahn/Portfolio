#include "MMOExportNavMeshCommandlet.h"
#include "MMOGameDataCsv.h"
#include "Algo/AllOf.h"
#include "Algo/AnyOf.h"
#include "Algo/Reverse.h"
#include "Algo/Rotate.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "NavMesh/RecastNavMesh.h"
#include "Serialization/MemoryWriter.h"
#include "UObject/Package.h"

namespace
{
	constexpr uint32 FileMagic = 0x56414E4D; // "MNAV"
	constexpr uint32 FileVersion = 1;
	// 게임이 땅 위의 점을 정수 점으로 옮기는 거리(CNavMesh::ProjectPoint)의 한도다. CNavMesh.h의 kMaxProjectionCm와 같다.
	constexpr double MaxProjectionCm = 2.;
	// 한도를 넘는지만 알면 되므로 여기까지만 잰다. 더 먼 곳은 이 값으로 나온다.
	constexpr double MeasuredProjectionCm = MaxProjectionCm + 1.;

	struct FNavLink
	{
		int32 Neighbor;
		FIntPoint Start;
		FIntPoint End;
	};

	struct FNavPolygon
	{
		TArray<FIntPoint> Vertices;
		TArray<FNavLink> Links;
		double Height;
	};

	int32 Fail(const FString& Reason)
	{
		UE_LOG(LogTemp, Error, TEXT("event=navmesh_export_failed reason=%s | 내비메시를 내보내지 못했습니다. 파일은 바꾸지 않았습니다."), *Reason);
		return 1;
	}

	FIntPoint RoundToCm(const FVector& Location)
	{
		return FIntPoint(FMath::RoundToInt32(Location.X), FMath::RoundToInt32(Location.Y));
	}

	bool IsBefore(const FIntPoint& A, const FIntPoint& B)
	{
		return A.X != B.X ? A.X < B.X : A.Y < B.Y;
	}

	// (B - A) x (C - A). 0이면 세 점이 한 직선 위에 있다.
	int64 Cross(const FIntPoint& A, const FIntPoint& B, const FIntPoint& C)
	{
		return static_cast<int64>(B.X - A.X) * (C.Y - A.Y) - static_cast<int64>(B.Y - A.Y) * (C.X - A.X);
	}

	int64 Dot(const FIntPoint& A, const FIntPoint& B)
	{
		return static_cast<int64>(A.X) * B.X + static_cast<int64>(A.Y) * B.Y;
	}

	int64 GetDoubleArea(const TArray<FIntPoint>& Vertices)
	{
		int64 Area = 0;
		for (int32 Index = 2; Index < Vertices.Num(); ++Index)
		{
			Area += Cross(Vertices[0], Vertices[Index - 1], Vertices[Index]);
		}
		return Area;
	}

	bool IsConvex(const TArray<FIntPoint>& Vertices)
	{
		const int32 Count = Vertices.Num();
		for (int32 Index = 0; Index < Count; ++Index)
		{
			if (Cross(Vertices[Index], Vertices[(Index + 1) % Count], Vertices[(Index + 2) % Count]) < 0)
			{
				return false;
			}
		}
		return true;
	}

	bool Contains(const TArray<FIntPoint>& Vertices, const FIntPoint& Point)
	{
		for (int32 Index = 0; Index < Vertices.Num(); ++Index)
		{
			if (Cross(Vertices[Index], Vertices[(Index + 1) % Vertices.Num()], Point) < 0)
			{
				return false;
			}
		}
		return true;
	}

	// A의 변 하나를 기준으로 B가 모두 바깥이거나 변 위에 있으면 두 폴리곤은 겹치지 않는다.
	bool HasSeparatingEdge(const TArray<FIntPoint>& A, const TArray<FIntPoint>& B)
	{
		for (int32 Index = 0; Index < A.Num(); ++Index)
		{
			const FIntPoint& Start = A[Index];
			const FIntPoint& End = A[(Index + 1) % A.Num()];
			if (Start != End && Algo::AllOf(B, [&](const FIntPoint& Point) { return Cross(Start, End, Point) <= 0; }))
			{
				return true;
			}
		}
		return false;
	}

	// 두 폴리곤의 맞닿은 변이 겹치는 부분을 구한다. 방향은 A의 변과 같다. 맞닿은 변이 없으면 false다.
	// - 엔진이 주는 통행 선분은 타일 경계에서 변 길이의 1/255 단위로 잘려 있어 실제와 몇 cm 어긋난다.
	bool FindPortal(const TArray<FIntPoint>& A, const TArray<FIntPoint>& B, FIntPoint& OutStart, FIntPoint& OutEnd)
	{
		for (int32 IndexA = 0; IndexA < A.Num(); ++IndexA)
		{
			const FIntPoint& StartA = A[IndexA];
			const FIntPoint& EndA = A[(IndexA + 1) % A.Num()];
			const FIntPoint Edge = EndA - StartA;
			for (int32 IndexB = 0; IndexB < B.Num(); ++IndexB)
			{
				// 이웃한 두 폴리곤은 같은 쪽으로 돌므로 맞닿은 변의 방향은 서로 반대다.
				const FIntPoint& StartB = B[IndexB];
				const FIntPoint& EndB = B[(IndexB + 1) % B.Num()];
				if (Cross(StartA, EndA, StartB) != 0 || Cross(StartA, EndA, EndB) != 0 || Dot(Edge, EndB - StartB) >= 0)
				{
					continue;
				}
				OutStart = Dot(EndB - StartA, Edge) > 0 ? EndB : StartA;
				OutEnd = Dot(StartB - EndA, Edge) < 0 ? StartB : EndA;
				if (Dot(OutEnd - OutStart, Edge) > 0)
				{
					return true;
				}
			}
		}
		return false;
	}

	bool ReadPolygons(const ARecastNavMesh& NavMesh, TArray<FNavPolygon>& OutPolygons, double& OutMaxRoundingCm, FString& OutReason)
	{
		TArray<FNavTileRef> Tiles;
		NavMesh.GetAllNavMeshTiles(Tiles);
		TArray<FNavPoly> Polys;
		for (const FNavTileRef Tile : Tiles)
		{
			NavMesh.GetPolysInTile(Tile, Polys);
		}

		// 1. 정점을 정수로 바꾼다. 도는 방향을 맞추고, 가장 작은 정점에서 시작하게 돌려 다시 내보내도 같은 순서가 되게 한다.
		TMap<NavNodeRef, int32> IndexByRef;
		TArray<TPair<NavNodeRef, FNavPolygon>> Read;
		for (const FNavPoly& Poly : Polys)
		{
			TArray<FVector> Locations;
			NavMesh.GetPolyVerts(Poly.Ref, Locations);
			FNavPolygon Polygon;
			Polygon.Height = Poly.Center.Z;
			for (const FVector& Location : Locations)
			{
				const FIntPoint Vertex = RoundToCm(Location);
				OutMaxRoundingCm = FMath::Max(OutMaxRoundingCm, FVector2D::Distance(FVector2D(Location), FVector2D(Vertex)));
				if (Polygon.Vertices.Contains(Vertex))
				{
					OutReason = FString::Printf(TEXT("vertex_duplicated x=%d y=%d"), Vertex.X, Vertex.Y);
					return false;
				}
				Polygon.Vertices.Add(Vertex);
			}
			if (GetDoubleArea(Polygon.Vertices) < 0)
			{
				Algo::Reverse(Polygon.Vertices);
			}
			if (GetDoubleArea(Polygon.Vertices) <= 0 || !IsConvex(Polygon.Vertices))
			{
				OutReason = FString::Printf(TEXT("polygon_degenerate x=%.1f y=%.1f"), Poly.Center.X, Poly.Center.Y);
				return false;
			}
			int32 First = 0;
			for (int32 Index = 1; Index < Polygon.Vertices.Num(); ++Index)
			{
				First = IsBefore(Polygon.Vertices[Index], Polygon.Vertices[First]) ? Index : First;
			}
			Algo::Rotate(Polygon.Vertices, First);
			Read.Emplace(Poly.Ref, MoveTemp(Polygon));
		}
		Read.Sort([](const TPair<NavNodeRef, FNavPolygon>& A, const TPair<NavNodeRef, FNavPolygon>& B)
			{
				const TArray<FIntPoint>& Left = A.Value.Vertices;
				const TArray<FIntPoint>& Right = B.Value.Vertices;
				for (int32 Index = 0; Index < FMath::Min(Left.Num(), Right.Num()); ++Index)
				{
					if (Left[Index] != Right[Index])
					{
						return IsBefore(Left[Index], Right[Index]);
					}
				}
				return Left.Num() != Right.Num() ? Left.Num() < Right.Num() : A.Value.Height < B.Value.Height;
			});
		for (int32 Index = 0; Index < Read.Num(); ++Index)
		{
			IndexByRef.Add(Read[Index].Key, Index);
		}

		// 2. 이웃을 읽고 통행 선분을 구한다.
		for (TPair<NavNodeRef, FNavPolygon>& Entry : Read)
		{
			TArray<NavNodeRef> Neighbors;
			NavMesh.GetPolyNeighbors(Entry.Key, Neighbors);
			for (const NavNodeRef NeighborRef : Neighbors)
			{
				const int32* Neighbor = IndexByRef.Find(NeighborRef);
				if (!Neighbor)
				{
					continue;
				}
				FNavLink Link{*Neighbor};
				if (!FindPortal(Entry.Value.Vertices, Read[*Neighbor].Value.Vertices, Link.Start, Link.End))
				{
					OutReason = FString::Printf(TEXT("portal_missing x=%d y=%d"), Entry.Value.Vertices[0].X, Entry.Value.Vertices[0].Y);
					return false;
				}
				Entry.Value.Links.Add(Link);
			}
			Entry.Value.Links.Sort([](const FNavLink& A, const FNavLink& B)
				{
					return A.Start != B.Start ? IsBefore(A.Start, B.Start) : A.Neighbor < B.Neighbor;
				});
		}
		for (TPair<NavNodeRef, FNavPolygon>& Entry : Read)
		{
			OutPolygons.Add(MoveTemp(Entry.Value));
		}
		return true;
	}

	// 스폰 좌표가 있는 폴리곤에서 이웃을 따라 닿는 것만 남기고 번호를 다시 매긴다. 스폰 좌표가 내비메시 밖이면 false다.
	bool KeepReachable(const FIntPoint& Spawn, TArray<FNavPolygon>& InOutPolygons)
	{
		// 바위 윗면이 스폰 위에 걸쳐 있어도 땅에서 시작하도록 가장 낮은 폴리곤을 고른다.
		int32 First = INDEX_NONE;
		for (int32 Index = 0; Index < InOutPolygons.Num(); ++Index)
		{
			if (Contains(InOutPolygons[Index].Vertices, Spawn) &&
				(First == INDEX_NONE || InOutPolygons[Index].Height < InOutPolygons[First].Height))
			{
				First = Index;
			}
		}
		if (First == INDEX_NONE)
		{
			return false;
		}

		TSet<int32> Visited{First};
		TArray<int32> Pending{First};
		while (!Pending.IsEmpty())
		{
			for (const FNavLink& Link : InOutPolygons[Pending.Pop()].Links)
			{
				bool bAlreadyVisited = false;
				Visited.Add(Link.Neighbor, &bAlreadyVisited);
				if (!bAlreadyVisited)
				{
					Pending.Add(Link.Neighbor);
				}
			}
		}

		TArray<int32> Kept = Visited.Array();
		Kept.Sort();
		TMap<int32, int32> NewIndices;
		for (const int32 Index : Kept)
		{
			NewIndices.Add(Index, NewIndices.Num());
		}
		TArray<FNavPolygon> Polygons;
		for (const int32 Index : Kept)
		{
			FNavPolygon& Polygon = Polygons.Add_GetRef(MoveTemp(InOutPolygons[Index]));
			for (FNavLink& Link : Polygon.Links)
			{
				Link.Neighbor = NewIndices[Link.Neighbor];
			}
		}
		InOutPolygons = MoveTemp(Polygons);
		return true;
	}

	// 서버 좌표는 2차원이라 위아래로 겹친 폴리곤을 구분할 수 없다.
	bool FindOverlap(const TArray<FNavPolygon>& Polygons, FIntPoint& OutAt)
	{
		TArray<FIntRect> Bounds;
		for (const FNavPolygon& Polygon : Polygons)
		{
			FIntRect& Rect = Bounds.Emplace_GetRef(Polygon.Vertices[0], Polygon.Vertices[0]);
			for (const FIntPoint& Vertex : Polygon.Vertices)
			{
				Rect.Include(Vertex);
			}
		}
		for (int32 A = 0; A < Polygons.Num(); ++A)
		{
			for (int32 B = A + 1; B < Polygons.Num(); ++B)
			{
				if (Bounds[A].Intersect(Bounds[B]) && !HasSeparatingEdge(Polygons[A].Vertices, Polygons[B].Vertices) &&
					!HasSeparatingEdge(Polygons[B].Vertices, Polygons[A].Vertices))
				{
					OutAt = Polygons[A].Vertices[0];
					return true;
				}
			}
		}
		return false;
	}

	bool IsWalkable(const TArray<const FNavPolygon*>& Polygons, const FIntPoint& Point)
	{
		return Algo::AnyOf(Polygons, [&](const FNavPolygon* Polygon) { return Contains(Polygon->Vertices, Point); });
	}

	// Point에서 가장 가까운 땅 위의 정수 점까지의 거리다. MeasuredProjectionCm 안에 없으면 그 값이다.
	double GetProjection(const TArray<const FNavPolygon*>& Polygons, const FVector2D& Point)
	{
		double NearestCm = MeasuredProjectionCm;
		const int32 Reach = FMath::CeilToInt32(NearestCm);
		const FIntPoint Rounded(FMath::RoundToInt32(Point.X), FMath::RoundToInt32(Point.Y));
		for (int32 Y = -Reach; Y <= Reach; ++Y)
		{
			for (int32 X = -Reach; X <= Reach; ++X)
			{
				const FIntPoint Candidate = Rounded + FIntPoint(X, Y);
				const double DistanceCm = FVector2D::Distance(Point, FVector2D(Candidate));
				if (DistanceCm < NearestCm && IsWalkable(Polygons, Candidate))
				{
					NearestCm = DistanceCm;
				}
			}
		}
		return NearestCm;
	}

	// 중심이 Center이고 한 변이 (Half * 2)인 칸이 폴리곤과 만나는지 본다.
	bool IntersectsCell(const TArray<FIntPoint>& Vertices, const FVector2D& Center, double Half)
	{
		FBox2D Bounds(ForceInit);
		for (int32 Index = 0; Index < Vertices.Num(); ++Index)
		{
			const FVector2D Start(Vertices[Index]);
			const FVector2D Edge = FVector2D(Vertices[(Index + 1) % Vertices.Num()]) - Start;
			if (FVector2D::CrossProduct(Edge, Center - Start) + Half * (FMath::Abs(Edge.X) + FMath::Abs(Edge.Y)) < 0.)
			{
				return false;
			}
			Bounds += Start;
		}
		return Bounds.Intersect(FBox2D(Center - FVector2D(Half), Center + FVector2D(Half)));
	}

	// 칸 안의 땅에서 GetProjection의 최댓값을 찾아 InOutMaxCm을 키운다.
	// - 점을 1 cm 옮기면 거리도 1 cm까지만 변한다. 그래서 칸 안의 값은 (중심의 값 + 중심에서 꼭짓점까지)를 넘지 않는다.
	// - 지금 최댓값을 넘을 수 있는 칸만 넷으로 나눠 다시 본다.
	void MeasureCell(const FNavPolygon& Polygon, const TArray<const FNavPolygon*>& Nearby, const FVector2D& Center, double Half,
		double& InOutMaxCm, FVector2D& OutAt)
	{
		if (!IntersectsCell(Polygon.Vertices, Center, Half))
		{
			return;
		}
		const double RadiusCm = Half * UE_DOUBLE_SQRT_2;
		const double UpperCm = GetProjection(Nearby, Center) + RadiusCm;
		if (UpperCm <= InOutMaxCm)
		{
			return;
		}
		if (RadiusCm < 0.01)
		{
			InOutMaxCm = UpperCm;
			OutAt = Center;
			return;
		}
		const double Quarter = Half / 2.;
		for (const FVector2D& Offset : {FVector2D(-Quarter, -Quarter), FVector2D(Quarter, -Quarter), FVector2D(-Quarter, Quarter),
			FVector2D(Quarter, Quarter)})
		{
			MeasureCell(Polygon, Nearby, Center + Offset, Quarter, InOutMaxCm, OutAt);
		}
	}

	// 땅 위의 점에서 가장 가까운 땅 위의 정수 점까지 거리의 최댓값이다.
	// - 실제 값이 MeasuredProjectionCm 이하면 실제보다 작지 않고, 많아야 0.02 cm 크다. 넘으면 MeasuredProjectionCm쯤으로 나온다.
	double GetMaxProjection(const TArray<FNavPolygon>& Polygons, FVector2D& OutAt)
	{
		const auto GetBounds = [](const FNavPolygon& Polygon)
			{
				FBox2D Bounds(ForceInit);
				for (const FIntPoint& Vertex : Polygon.Vertices)
				{
					Bounds += FVector2D(Vertex);
				}
				return Bounds;
			};

		// 네 꼭짓점이 모두 땅인 1 cm 칸의 최댓값이다. 넘을 수 있는 칸은 꼭짓점이 땅 밖인 칸이고, 거기에는 폴리곤의 변이 지난다.
		double MaxCm = UE_DOUBLE_INV_SQRT_2;
		for (const FNavPolygon& Polygon : Polygons)
		{
			// 칸의 꼭짓점과 GetProjection이 살펴보는 점까지 덮는 폴리곤들이다.
			const FBox2D Reach = GetBounds(Polygon).ExpandBy(MeasuredProjectionCm + 3.);
			TArray<const FNavPolygon*> Nearby;
			for (const FNavPolygon& Other : Polygons)
			{
				if (Reach.Intersect(GetBounds(Other)))
				{
					Nearby.Add(&Other);
				}
			}

			TSet<FIntPoint> Cells;
			for (int32 Index = 0; Index < Polygon.Vertices.Num(); ++Index)
			{
				const FVector2D Start(Polygon.Vertices[Index]);
				const FVector2D End(Polygon.Vertices[(Index + 1) % Polygon.Vertices.Num()]);
				const int32 StepCount = FMath::CeilToInt32(FVector2D::Distance(Start, End) * 2.);
				for (int32 Step = 0; Step <= StepCount; ++Step)
				{
					const FVector2D Point = FMath::Lerp(Start, End, static_cast<double>(Step) / StepCount);
					const FIntPoint Cell(FMath::FloorToInt32(Point.X), FMath::FloorToInt32(Point.Y));
					for (int32 Side = 0; Side < 9; ++Side)
					{
						Cells.Add(Cell + FIntPoint(Side % 3 - 1, Side / 3 - 1));
					}
				}
			}
			for (const FIntPoint& Cell : Cells)
			{
				if (!IsWalkable(Nearby, Cell) || !IsWalkable(Nearby, Cell + FIntPoint(1, 0)) ||
					!IsWalkable(Nearby, Cell + FIntPoint(0, 1)) || !IsWalkable(Nearby, Cell + FIntPoint(1, 1)))
				{
					MeasureCell(Polygon, Nearby, FVector2D(Cell) + FVector2D(0.5), 0.5, MaxCm, OutAt);
				}
			}
		}
		return MaxCm;
	}

	TArray<uint8> MakeFileBytes(uint32 MapId, const TArray<FNavPolygon>& Polygons)
	{
		TArray<FIntPoint> Vertices;
		TMap<FIntPoint, int32> VertexIndices;
		int32 LinkCount = 0;
		for (const FNavPolygon& Polygon : Polygons)
		{
			for (const FIntPoint& Vertex : Polygon.Vertices)
			{
				if (!VertexIndices.Contains(Vertex))
				{
					VertexIndices.Add(Vertex, Vertices.Add(Vertex));
				}
			}
			LinkCount += Polygon.Links.Num();
		}

		TArray<uint8> Bytes;
		FMemoryWriter Writer(Bytes);
		const auto Write = [&Writer](auto Value)
			{
				static_assert(sizeof(Value) == 4);
				Writer << Value;
			};
		Write(FileMagic);
		Write(FileVersion);
		Write(MapId);
		Write(Vertices.Num());
		Write(Polygons.Num());
		Write(LinkCount);
		for (const FIntPoint& Vertex : Vertices)
		{
			Write(Vertex.X);
			Write(Vertex.Y);
		}
		for (const FNavPolygon& Polygon : Polygons)
		{
			Write(Polygon.Vertices.Num());
			for (const FIntPoint& Vertex : Polygon.Vertices)
			{
				Write(VertexIndices[Vertex]);
			}
			Write(Polygon.Links.Num());
			for (const FNavLink& Link : Polygon.Links)
			{
				Write(Link.Neighbor);
				Write(Link.Start.X);
				Write(Link.Start.Y);
				Write(Link.End.X);
				Write(Link.End.Y);
			}
		}
		return Bytes;
	}
}

int32 UMMOExportNavMeshCommandlet::Main(const FString& Params)
{
	FString CsvDir = FPaths::Combine(FPaths::ProjectDir(), TEXT("../../GameData/Csv"));
	FString OutDir = FPaths::Combine(FPaths::ProjectDir(), TEXT("../../GameData/NavMesh"));
	FParse::Value(*Params, TEXT("CsvDir="), CsvDir);
	FParse::Value(*Params, TEXT("OutDir="), OutDir);
	OutDir = FPaths::ConvertRelativePathToFull(OutDir);

	TArray<TArray<FString>> Maps;
	TArray<TArray<FString>> Characters;
	if (!MMOGameDataCsv::LoadColumns(FPaths::Combine(CsvDir, TEXT("Map.csv")), {TEXT("MapId"), TEXT("LevelAssetPath"), TEXT("MinXCm"),
		TEXT("MinYCm"), TEXT("MaxXCm"), TEXT("MaxYCm"), TEXT("SpawnXCm"), TEXT("SpawnYCm")}, Maps) ||
		!MMOGameDataCsv::LoadColumns(FPaths::Combine(CsvDir, TEXT("CharacterBaseStats.csv")), {TEXT("BodyRadiusCm")}, Characters))
	{
		return Fail(TEXT("csv_invalid"));
	}

	TArray<TPair<FString, TArray<uint8>>> Files;
	for (const TArray<FString>& Map : Maps)
	{
		const uint32 MapId = FCString::Strtoui64(*Map[0], nullptr, 10);
		const FString& LevelPath = Map[1];
		const FIntRect MapBounds(FCString::Atoi(*Map[2]), FCString::Atoi(*Map[3]), FCString::Atoi(*Map[4]), FCString::Atoi(*Map[5]));
		const FIntPoint Spawn(FCString::Atoi(*Map[6]), FCString::Atoi(*Map[7]));

		UPackage* Package = FPackageName::DoesPackageExist(LevelPath) ? LoadPackage(nullptr, *LevelPath, LOAD_None) : nullptr;
		const UWorld* World = Package ? UWorld::FindWorldInPackage(Package) : nullptr;
		if (!World || !World->PersistentLevel)
		{
			return Fail(FString::Printf(TEXT("level_missing map=%u level=%s"), MapId, *LevelPath));
		}
		const ARecastNavMesh* NavMesh = nullptr;
		World->PersistentLevel->Actors.FindItemByClass(&NavMesh);
		if (!NavMesh)
		{
			return Fail(FString::Printf(TEXT("navmesh_missing map=%u level=%s"), MapId, *LevelPath));
		}
		for (const TArray<FString>& Character : Characters)
		{
			if (NavMesh->AgentRadius != FCString::Atof(*Character[0]))
			{
				return Fail(FString::Printf(TEXT("agent_radius_mismatch map=%u navmesh=%.1f body=%s"), MapId, NavMesh->AgentRadius,
					*Character[0]));
			}
		}

		TArray<FNavPolygon> Polygons;
		double MaxRoundingCm = 0.;
		FString Reason;
		if (!ReadPolygons(*NavMesh, Polygons, MaxRoundingCm, Reason))
		{
			return Fail(FString::Printf(TEXT("%s map=%u"), *Reason, MapId));
		}
		const int32 ReadCount = Polygons.Num();
		if (!KeepReachable(Spawn, Polygons))
		{
			return Fail(FString::Printf(TEXT("spawn_outside_navmesh map=%u x=%d y=%d"), MapId, Spawn.X, Spawn.Y));
		}
		int32 VertexSlots = 0;
		for (const FNavPolygon& Polygon : Polygons)
		{
			for (const FIntPoint& Vertex : Polygon.Vertices)
			{
				if (Vertex.X < MapBounds.Min.X || Vertex.Y < MapBounds.Min.Y || Vertex.X > MapBounds.Max.X || Vertex.Y > MapBounds.Max.Y)
				{
					return Fail(FString::Printf(TEXT("vertex_outside_map map=%u x=%d y=%d"), MapId, Vertex.X, Vertex.Y));
				}
			}
			VertexSlots += Polygon.Vertices.Num();
		}
		FIntPoint OverlapAt;
		if (FindOverlap(Polygons, OverlapAt))
		{
			return Fail(FString::Printf(TEXT("polygons_overlap map=%u x=%d y=%d"), MapId, OverlapAt.X, OverlapAt.Y));
		}

		FVector2D FarthestAt = FVector2D::ZeroVector;
		const double ProjectionCm = GetMaxProjection(Polygons, FarthestAt);
		if (ProjectionCm > MaxProjectionCm)
		{
			return Fail(FString::Printf(TEXT("ground_too_sharp map=%u x=%.1f y=%.1f projection_cm=%.2f measured_up_to_cm=%.1f "
				"limit_cm=%.1f"), MapId, FarthestAt.X, FarthestAt.Y, ProjectionCm, MeasuredProjectionCm, MaxProjectionCm));
		}

		Files.Emplace(FPaths::Combine(OutDir, FString::Printf(TEXT("%u.navmesh"), MapId)),
			MakeFileBytes(MapId, Polygons));
		UE_LOG(LogTemp, Display, TEXT("event=navmesh_level_read map=%u level=%s polygons=%d unreachable=%d vertices_per_polygon=%.1f "
			"max_rounding_cm=%.3f max_projection_cm=%.2f bytes=%d"), MapId, *LevelPath, Polygons.Num(), ReadCount - Polygons.Num(),
			static_cast<double>(VertexSlots) / Polygons.Num(), MaxRoundingCm, ProjectionCm, Files.Last().Value.Num());
	}

	for (const TPair<FString, TArray<uint8>>& File : Files)
	{
		if (!FFileHelper::SaveArrayToFile(File.Value, *File.Key))
		{
			UE_LOG(LogTemp, Error, TEXT("event=navmesh_export_failed reason=write_failed path=%s | 내비메시 파일을 쓰지 못했습니다."), *File.Key);
			return 1;
		}
	}
	UE_LOG(LogTemp, Display, TEXT("event=navmesh_export_done dir=%s count=%d | 내비메시 파일을 썼습니다."), *OutDir, Files.Num());
	return 0;
}
