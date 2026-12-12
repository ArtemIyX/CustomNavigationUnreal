// Created by Stalker7274

#include "Geometry/CustomNavigationGeometryCollector.h"
#include "Geometry/CustomNavigationBoxGeometry.h"

namespace CustomNavigationPrivate
{
	static const FName StageCollect(TEXT("Collect"));

	static bool VolumesEqual(const TArray<FCustomNavSolidVolume>& A, TConstArrayView<FCustomNavSolidVolume> B)
	{
		if (A.Num() != B.Num())
		{
			return false;
		}
		for (int32 Index = 0; Index < A.Num(); ++Index)
		{
			if (!A[Index].Equals(B[Index]))
			{
				return false;
			}
		}
		return true;
	}

	static bool PayloadEquals(const FCustomNavGeometryChunk& Chunk, TConstArrayView<FVector> Vertices, TConstArrayView<int32> Indices, TConstArrayView<uint8> Areas,
	                          TConstArrayView<FCustomNavSolidVolume> Volumes)
	{
		if (Chunk.Vertices.Num() != Vertices.Num() || Chunk.Indices.Num() != Indices.Num() || Chunk.TriangleAreas.Num() != Areas.Num()
			|| !VolumesEqual(Chunk.SolidVolumes, Volumes))
		{
			return false;
		}
		// Bitwise comparison: a duplicate must be exactly the same data, NaNs included.
		return FMemory::Memcmp(Chunk.Vertices.GetData(), Vertices.GetData(), Vertices.Num() * sizeof(FVector)) == 0
			&& FMemory::Memcmp(Chunk.Indices.GetData(), Indices.GetData(), Indices.Num() * sizeof(int32)) == 0
			&& FMemory::Memcmp(Chunk.TriangleAreas.GetData(), Areas.GetData(), Areas.Num() * sizeof(uint8)) == 0;
	}
}

bool FCustomNavGeometryCollector::AddChunk(const FCustomNavSourceKey& Key, uint64 Revision,
                                           TConstArrayView<FVector> Vertices, TConstArrayView<int32> Indices,
                                           TConstArrayView<uint8> TriangleAreas)
{
	return AddChunkWithVolumes(
		Key, Revision, Vertices, Indices, TriangleAreas, TConstArrayView<FCustomNavSolidVolume>());
}

bool FCustomNavGeometryCollector::AddChunkWithVolumes(const FCustomNavSourceKey& Key, uint64 Revision,
	TConstArrayView<FVector> Vertices, TConstArrayView<int32> Indices, TConstArrayView<uint8> TriangleAreas,
	TConstArrayView<FCustomNavSolidVolume> SolidVolumes)
{
	using namespace CustomNavigationPrivate;

	if (Indices.Num() % 3 != 0)
	{
		Diagnostics.Error(ECustomNavDiagnosticCode::BadIndexCount, StageCollect,
			FString::Printf(TEXT("Index count %d is not a multiple of 3 (provider %s)"), Indices.Num(), *CurrentProviderName), Key.ToString());
		return false;
	}
	if (TriangleAreas.Num() != 0 && TriangleAreas.Num() != Indices.Num() / 3)
	{
		Diagnostics.Error(ECustomNavDiagnosticCode::BadAreaCount, StageCollect,
			FString::Printf(TEXT("%d area ids for %d triangles (provider %s)"), TriangleAreas.Num(), Indices.Num() / 3, *CurrentProviderName), Key.ToString());
		return false;
	}

	if (const int32* ExistingIndex = ChunkIndexByKey.Find(Key))
	{
		FCustomNavGeometryChunk& Existing = Chunks[*ExistingIndex];
		if (Existing.Revision == Revision && PayloadEquals(Existing, Vertices, Indices, TriangleAreas, SolidVolumes))
		{
			Diagnostics.Add(ECustomNavDiagnosticSeverity::Info, ECustomNavDiagnosticCode::DuplicateSourceSkipped, StageCollect,
				FString::Printf(TEXT("Identical source from %s and %s collected once"), *Existing.ProviderName, *CurrentProviderName), Key.ToString());
			return true;
		}
		if (Existing.ProviderPriority != CurrentProviderPriority)
		{
			const bool bReplace = CurrentProviderPriority > Existing.ProviderPriority;
			Diagnostics.Warning(ECustomNavDiagnosticCode::DuplicateSourceSkipped, StageCollect,
				FString::Printf(TEXT("Conflicting source resolved by priority: kept %s (priority %d), ignored %s (priority %d)"),
					bReplace ? *CurrentProviderName : *Existing.ProviderName, FMath::Max(CurrentProviderPriority, Existing.ProviderPriority),
					bReplace ? *Existing.ProviderName : *CurrentProviderName, FMath::Min(CurrentProviderPriority, Existing.ProviderPriority)),
				Key.ToString());
			if (bReplace)
			{
				Existing.Revision = Revision;
				Existing.Vertices = TArray<FVector>(Vertices);
				Existing.Indices = TArray<int32>(Indices);
				Existing.TriangleAreas = TArray<uint8>(TriangleAreas);
				Existing.SolidVolumes = TArray<FCustomNavSolidVolume>(SolidVolumes);
				Existing.ProviderPriority = CurrentProviderPriority;
				Existing.ProviderName = CurrentProviderName;
			}
			return true;
		}
		bHasConflict = true;
		Diagnostics.Error(ECustomNavDiagnosticCode::SourceConflict, StageCollect,
			FString::Printf(TEXT("Providers %s and %s report different geometry for the same source (revisions %llu / %llu) with equal priority %d"),
				*Existing.ProviderName, *CurrentProviderName, Existing.Revision, Revision, CurrentProviderPriority),
			Key.ToString());
		return false;
	}

	FCustomNavGeometryChunk& Chunk = Chunks.AddDefaulted_GetRef();
	Chunk.Key = Key;
	Chunk.Revision = Revision;
	Chunk.Vertices = TArray<FVector>(Vertices);
	Chunk.Indices = TArray<int32>(Indices);
	Chunk.TriangleAreas = TArray<uint8>(TriangleAreas);
	Chunk.SolidVolumes = TArray<FCustomNavSolidVolume>(SolidVolumes);
	Chunk.ProviderPriority = CurrentProviderPriority;
	Chunk.ProviderName = CurrentProviderName;
	ChunkIndexByKey.Add(Key, Chunks.Num() - 1);
	return true;
}

bool FCustomNavGeometryCollector::AddBox(const FCustomNavSourceKey& Key, uint64 Revision, const FBox& Box, uint8 Area)
{
	TArray<FVector> Vertices;
	TArray<int32> Indices;
	FCustomNavBoxGeometry::MakeAxisAlignedBoxTriangles(Box, Vertices, Indices);
	TArray<uint8> Areas;
	if (Area != CustomNavigation::Area::Walkable)
	{
		Areas.Init(Area, Indices.Num() / 3);
	}
	return AddChunk(Key, Revision, Vertices, Indices, Areas);
}

bool FCustomNavGeometryCollector::AddOrientedBox(const FCustomNavSourceKey& Key, uint64 Revision, const FTransform& BoxToWorld, const FVector& Extent, uint8 Area)
{
	TArray<FVector> Vertices;
	TArray<int32> Indices;
	FCustomNavBoxGeometry::MakeTriangles(BoxToWorld, Extent, Vertices, Indices);
	TArray<uint8> Areas;
	if (Area != CustomNavigation::Area::Walkable)
	{
		Areas.Init(Area, Indices.Num() / 3);
	}
	TArray<FCustomNavSolidVolume> Volumes;
	// An obstacle-only box must not get a walkable top: Recast's low-hanging-obstacle filter would make a low top
	// walkable again, and a normal solid volume keeps its top. A tilted one has no flat top, so its hull is used.
	const bool bIsObstacleOnly = Area == CustomNavigation::Area::Null;
	FCustomNavSolidVolume Volume;
	const bool bHasVolume = FCustomNavBoxGeometry::MakeSolidVolume(BoxToWorld, Extent, Volume)
		|| (bIsObstacleOnly && FCustomNavBoxGeometry::MakeHullVolume(BoxToWorld, Extent, Volume));
	if (bHasVolume)
	{
		Volume.bSolidTop = bIsObstacleOnly;
		Volumes.Add(MoveTemp(Volume));
	}
	return AddChunkWithVolumes(Key, Revision, Vertices, Indices, Areas, Volumes);
}

bool FCustomNavGeometryCollector::AddPlane(const FCustomNavSourceKey& Key, uint64 Revision, const FVector& Center, const FVector2D& HalfExtent, uint8 Area)
{
	TArray<FVector> Vertices;
	TArray<int32> Indices;
	FCustomNavBoxGeometry::MakePlaneTriangles(Center, HalfExtent, Vertices, Indices);
	TArray<uint8> Areas;
	if (Area != CustomNavigation::Area::Walkable)
	{
		Areas.Init(Area, Indices.Num() / 3);
	}
	return AddChunk(Key, Revision, Vertices, Indices, Areas);
}

// ---------------------------------------------------------------------------------------------------------------------
// FCustomNavHardcodedGeometryProvider
