// Created by Stalker7274

#include "Misc/AutomationTest.h"
#include "Navigation/CustomNavigationTypes.h"
#include "Navigation/Internal/CustomNavigationRecastBuilder.h"
#include "Navigation/Internal/CustomNavigationSnapshot.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace CustomNavigationObstacleArchTests
{
constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
/** Slack around the floor height when looking for floor polygons [cm]. */
constexpr double FloorSlack = 40.0;
constexpr double FloorHalfSize = 1000.0;
constexpr double RegionMinZ = -200.0;
constexpr double RegionMaxZ = 400.0;
/** Supports stand at |X| in [SupportInnerX, SupportOuterX]; the opening between them is clear. */
constexpr double SupportInnerX = 200.0;
constexpr double SupportOuterX = 300.0;
constexpr double SupportCenterX = 250.0;
constexpr double ArchHalfDepth = 100.0;
/** The lintel's underside is well above the default agent height. */
constexpr double LintelBottomZ = 250.0;
constexpr double ArchTopZ = 300.0;
constexpr int32 BoxCorners = 8;
constexpr int32 TriangleIndices = 3;

FCustomNavBuildToken MakeToken()
{
	FCustomNavBuildToken Token;
	Token.WorldLifetimeId = 1;
	Token.Key = FCustomNavRegionKey(TEXT("Test"));
	Token.DesiredRevision = 1;
	Token.RequestId = 1;
	return Token;
}

/** Closed box from Min to Max, wound outward, every triangle with Area. */
void AddBox(const FVector& Min, const FVector& Max, const uint8 Area, FCustomNavGeometryChunk& Chunk)
{
	const int32 First = Chunk.Vertices.Num();
	for (int32 Corner = 0; Corner < BoxCorners; ++Corner)
	{
		Chunk.Vertices.Add(FVector(
			(Corner & 1) != 0 ? Max.X : Min.X, (Corner & 2) != 0 ? Max.Y : Min.Y, (Corner & 4) != 0 ? Max.Z : Min.Z));
	}
	// Two triangles per face, counter-clockwise seen from outside.
	static const int32 Faces[] = {
		0, 2, 3, 0, 3, 1, 4, 5, 7, 4, 7, 6, 0, 1, 5, 0, 5, 4, 2, 6, 7, 2, 7, 3, 0, 4, 6, 0, 6, 2, 1, 3, 7, 1, 7, 5};
	for (const int32 Index : Faces)
	{
		Chunk.Indices.Add(First + Index);
	}
	const int32 NumTriangles = static_cast<int32>(UE_ARRAY_COUNT(Faces)) / TriangleIndices;
	for (int32 Triangle = 0; Triangle < NumTriangles; ++Triangle)
	{
		Chunk.TriangleAreas.Add(Area);
	}
}

/** One chunk with a walkable floor at Z = 0 and an obstacle-only arch of two supports and a lintel on it. */
FCustomNavGeometryChunk MakeFloorWithArch()
{
	FCustomNavGeometryChunk Chunk;
	Chunk.Key = FCustomNavSourceKey(TEXT("Test"), 1, 1);
	Chunk.Revision = 1;
	Chunk.Vertices = {FVector(-FloorHalfSize, -FloorHalfSize, 0.0), FVector(FloorHalfSize, -FloorHalfSize, 0.0),
		FVector(FloorHalfSize, FloorHalfSize, 0.0), FVector(-FloorHalfSize, FloorHalfSize, 0.0)};
	Chunk.Indices = {0, 1, 2, 0, 2, 3};
	Chunk.TriangleAreas = {CustomNavigation::Area::Walkable, CustomNavigation::Area::Walkable};
	const uint8 Null = CustomNavigation::Area::Null;
	AddBox(FVector(-SupportOuterX, -ArchHalfDepth, 0.0), FVector(-SupportInnerX, ArchHalfDepth, ArchTopZ), Null, Chunk);
	AddBox(FVector(SupportInnerX, -ArchHalfDepth, 0.0), FVector(SupportOuterX, ArchHalfDepth, ArchTopZ), Null, Chunk);
	AddBox(FVector(-SupportOuterX, -ArchHalfDepth, LintelBottomZ), FVector(SupportOuterX, ArchHalfDepth, ArchTopZ),
		Null, Chunk);
	return Chunk;
}

/** The solid-top prism over the arch's outline that obstacle-only complex meshes used to get. */
FCustomNavSolidVolume MakeOutlinePrism()
{
	FCustomNavSolidVolume Volume;
	Volume.MinZ = 0.0;
	Volume.MaxZ = ArchTopZ;
	Volume.bSolidTop = true;
	Volume.Footprint = {FVector2D(-SupportOuterX, -ArchHalfDepth), FVector2D(SupportOuterX, -ArchHalfDepth),
		FVector2D(SupportOuterX, ArchHalfDepth), FVector2D(-SupportOuterX, ArchHalfDepth)};
	return Volume;
}

/** Snapshot and build in one call; returns null and adds an error when the build fails. */
TSharedPtr<FCustomNavRegionMesh, ESPMode::ThreadSafe> Build(
	FAutomationTestBase& Test, const FCustomNavGeometryChunk& Chunk)
{
	const FBox Bounds(
		FVector(-FloorHalfSize, -FloorHalfSize, RegionMinZ), FVector(FloorHalfSize, FloorHalfSize, RegionMaxZ));
	const FCustomNavBuildSettings Settings;
	FCustomNavBuildSnapshot Snapshot;
	FCustomNavDiagnostics Diagnostics;
	const ECustomNavBuildStatus Status =
		CustomNavigation::BuildSnapshot(MakeToken(), Bounds, Settings, {Chunk}, Snapshot, Diagnostics);
	if (!Test.TestEqual(
			FString::Printf(TEXT("Snapshot\n%s"), *Diagnostics.ToString()), Status, ECustomNavBuildStatus::Success))
	{
		return nullptr;
	}
	FCustomNavBuildResult Result = FCustomNavRecastBuilder::Build(Snapshot, nullptr);
	Test.TestEqual(FString::Printf(TEXT("Build\n%s"), *Result.Diagnostics.ToString()), Result.Status,
		ECustomNavBuildStatus::Success);
	return Result.Mesh;
}

/** True if a polygon at floor level contains Point in XY. Polygons are CCW from +Z. */
bool IsFloorWalkable(const FCustomNavRegionMesh& Mesh, const FVector2D& Point)
{
	for (int32 Poly = 0; Poly < Mesh.NumPolygons(); ++Poly)
	{
		const int32 Start = Mesh.PolyOffsets[Poly];
		const int32 Count = Mesh.NumPolygonVerts(Poly);
		bool bInside = true;
		for (int32 Index = 0; Index < Count && bInside; ++Index)
		{
			const FVector& A = Mesh.PolyVertices[Mesh.PolyIndices[Start + Index]];
			const FVector& B = Mesh.PolyVertices[Mesh.PolyIndices[Start + (Index + 1) % Count]];
			const bool bHeightOk = FMath::Abs(A.Z) <= FloorSlack;
			const double Cross = (B.X - A.X) * (Point.Y - A.Y) - (B.Y - A.Y) * (Point.X - A.X);
			bInside = bHeightOk && Cross >= 0.0;
		}
		if (bInside)
		{
			return true;
		}
	}
	return false;
}
}

// ---------------------------------------------------------------------------------------------------------------------
// Obstacle-only arch from authored triangles: both supports block the floor, the opening under the lintel stays
// walkable. A prism over the arch's outline, as complex obstacles used to get, closes the opening.
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavObstacleArchTest, "CustomNavigation.Build.ObstacleArch", CustomNavigationObstacleArchTests::Flags)

bool FCustomNavObstacleArchTest::RunTest(const FString& Parameters)
{
	using namespace CustomNavigationObstacleArchTests;
	const FCustomNavGeometryChunk Arch = MakeFloorWithArch();
	const TSharedPtr<FCustomNavRegionMesh, ESPMode::ThreadSafe> Mesh = Build(*this, Arch);
	if (TestTrue(TEXT("Floor with the arch builds"), Mesh.IsValid()))
	{
		TestTrue(TEXT("Floor under the lintel walkable"), IsFloorWalkable(*Mesh, FVector2D::ZeroVector));
		TestFalse(TEXT("Left support blocks the floor"), IsFloorWalkable(*Mesh, FVector2D(-SupportCenterX, 0.0)));
		TestFalse(TEXT("Right support blocks the floor"), IsFloorWalkable(*Mesh, FVector2D(SupportCenterX, 0.0)));
	}
	FCustomNavGeometryChunk WithPrism = Arch;
	WithPrism.SolidVolumes.Add(MakeOutlinePrism());
	const TSharedPtr<FCustomNavRegionMesh, ESPMode::ThreadSafe> PrismMesh = Build(*this, WithPrism);
	if (TestTrue(TEXT("Floor with the arch and its outline prism builds"), PrismMesh.IsValid()))
	{
		TestFalse(TEXT("Outline prism closes the opening"), IsFloorWalkable(*PrismMesh, FVector2D::ZeroVector));
	}
	return true;
}

#endif
