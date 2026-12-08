// Created by Stalker7274

#include "Misc/AutomationTest.h"
#include "Navigation/CustomNavigationTypes.h"
#include "Navigation/Internal/CustomNavigationRecastBuilder.h"
#include "Navigation/Internal/CustomNavigationSnapshot.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace CustomNavigationSolidPlaneTests
{
constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
/** Slack around the floor height when looking for floor polygons [cm]. */
constexpr double FloorSlack = 40.0;
constexpr double SphereRadius = 1000.0;
/** Floor through the lower part of the sphere, where the sphere is much narrower than its outline. */
constexpr double SphereFloorZ = -900.0;
/** Inside the sphere's outline, outside the sphere at the floor's height. */
constexpr double BesideSphereX = 650.0;
constexpr int32 SphereLatitudes = 8;
constexpr int32 SphereLongitudes = 16;
constexpr double WedgeLength = 800.0;
constexpr double WedgeHalfWidth = 400.0;
constexpr double WedgeTopZ = 900.0;
/** Under the overhang: the sloped bottom is WedgeLength / 2 above the floor here. */
constexpr double UnderWedgeX = 400.0;

FCustomNavBuildToken MakeToken()
{
	FCustomNavBuildToken Token;
	Token.WorldLifetimeId = 1;
	Token.Key = FCustomNavRegionKey(TEXT("Test"));
	Token.DesiredRevision = 1;
	Token.RequestId = 1;
	return Token;
}

/** Upward square floor at Z with the given solid. */
FCustomNavGeometryChunk MakeFloorWithSolid(const double HalfSize, const double Z, const FCustomNavSolidVolume& Volume)
{
	FCustomNavGeometryChunk Chunk;
	Chunk.Key = FCustomNavSourceKey(TEXT("Test"), 1, 1);
	Chunk.Revision = 1;
	Chunk.Vertices = {FVector(-HalfSize, -HalfSize, Z), FVector(HalfSize, -HalfSize, Z), FVector(HalfSize, HalfSize, Z),
		FVector(-HalfSize, HalfSize, Z)};
	Chunk.Indices = {0, 1, 2, 0, 2, 3};
	Chunk.SolidVolumes.Add(Volume);
	return Chunk;
}

/** Snapshot and build in one call; returns null and adds an error when the build fails. */
TSharedPtr<FCustomNavRegionMesh, ESPMode::ThreadSafe> Build(
	FAutomationTestBase& Test, const FCustomNavGeometryChunk& Chunk, const FBox& Bounds)
{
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

/** True if a polygon near FloorZ contains Point in XY. Polygons are CCW from +Z. */
bool IsFloorWalkable(const FCustomNavRegionMesh& Mesh, const FVector2D& Point, const double FloorZ)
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
			const bool bHeightOk = FMath::Abs(A.Z - FloorZ) <= FloorSlack;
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

/** Sphere bounded by planes tangent to it, with the regular polygon around its equator as the outline. */
FCustomNavSolidVolume MakeSphere()
{
	FCustomNavSolidVolume Volume;
	Volume.MinZ = -SphereRadius;
	Volume.MaxZ = SphereRadius;
	const double OutlineRadius = SphereRadius / FMath::Cos(UE_DOUBLE_PI / SphereLongitudes);
	for (int32 Longitude = 0; Longitude < SphereLongitudes; ++Longitude)
	{
		const double Angle = UE_DOUBLE_TWO_PI * Longitude / SphereLongitudes;
		Volume.Footprint.Add(FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * OutlineRadius);
	}
	Volume.Planes.Add(FPlane(FVector::UpVector, SphereRadius));
	Volume.Planes.Add(FPlane(-FVector::UpVector, SphereRadius));
	for (int32 Latitude = 1; Latitude < SphereLatitudes; ++Latitude)
	{
		const double Pitch = UE_DOUBLE_PI * Latitude / SphereLatitudes - UE_DOUBLE_HALF_PI;
		for (int32 Longitude = 0; Longitude < SphereLongitudes; ++Longitude)
		{
			const double Yaw = UE_DOUBLE_TWO_PI * Longitude / SphereLongitudes;
			const FVector Normal(
				FMath::Cos(Pitch) * FMath::Cos(Yaw), FMath::Cos(Pitch) * FMath::Sin(Yaw), FMath::Sin(Pitch));
			Volume.Planes.Add(FPlane(Normal, SphereRadius));
		}
	}
	return Volume;
}

/** Box of WedgeLength x 2 * WedgeHalfWidth up to WedgeTopZ, cut from below by the plane Z = X (an overhang). */
FCustomNavSolidVolume MakeWedge()
{
	FCustomNavSolidVolume Volume;
	Volume.MinZ = 0.0;
	Volume.MaxZ = WedgeTopZ;
	Volume.Footprint = {FVector2D(0.0, -WedgeHalfWidth), FVector2D(WedgeLength, -WedgeHalfWidth),
		FVector2D(WedgeLength, WedgeHalfWidth), FVector2D(0.0, WedgeHalfWidth)};
	Volume.Planes = {FPlane(FVector(1.0, 0.0, -1.0).GetSafeNormal(), 0.0), FPlane(FVector::UpVector, WedgeTopZ),
		FPlane(-FVector::ForwardVector, 0.0), FPlane(FVector::ForwardVector, WedgeLength),
		FPlane(-FVector::RightVector, WedgeHalfWidth), FPlane(FVector::RightVector, WedgeHalfWidth)};
	return Volume;
}
}

// ---------------------------------------------------------------------------------------------------------------------
// Solids bounded by planes: the floor below a rounded or sloped bottom stays walkable outside the body, while the
// same outline as a plain prism removes it.
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavSolidVolumePlaneTest, "CustomNavigation.Build.SolidVolumePlanes", CustomNavigationSolidPlaneTests::Flags)

bool FCustomNavSolidVolumePlaneTest::RunTest(const FString& Parameters)
{
	using namespace CustomNavigationSolidPlaneTests;
	{
		constexpr double HalfSize = 1500.0;
		const FBox Bounds(FVector(-HalfSize, -HalfSize, SphereFloorZ - 200.0), FVector(HalfSize, HalfSize, 200.0));
		const FCustomNavSolidVolume Sphere = MakeSphere();
		const TSharedPtr<FCustomNavRegionMesh, ESPMode::ThreadSafe> Mesh =
			Build(*this, MakeFloorWithSolid(HalfSize, SphereFloorZ, Sphere), Bounds);
		if (TestTrue(TEXT("Floor under the sphere builds"), Mesh.IsValid()))
		{
			TestFalse(TEXT("No floor inside the sphere"), IsFloorWalkable(*Mesh, FVector2D::ZeroVector, SphereFloorZ));
			TestTrue(TEXT("Floor beside the sphere's bottom walkable"),
				IsFloorWalkable(*Mesh, FVector2D(BesideSphereX, 0.0), SphereFloorZ));
		}
		FCustomNavSolidVolume Prism = Sphere;
		Prism.Planes.Reset();
		const TSharedPtr<FCustomNavRegionMesh, ESPMode::ThreadSafe> PrismMesh =
			Build(*this, MakeFloorWithSolid(HalfSize, SphereFloorZ, Prism), Bounds);
		if (TestTrue(TEXT("Floor under the prism builds"), PrismMesh.IsValid()))
		{
			TestFalse(TEXT("Prism removes the floor within its outline"),
				IsFloorWalkable(*PrismMesh, FVector2D(BesideSphereX, 0.0), SphereFloorZ));
		}
	}
	{
		constexpr double HalfSize = 1000.0;
		const FBox Bounds(FVector(-HalfSize, -HalfSize, -200.0), FVector(HalfSize, HalfSize, WedgeTopZ + 100.0));
		const FCustomNavSolidVolume Wedge = MakeWedge();
		const TSharedPtr<FCustomNavRegionMesh, ESPMode::ThreadSafe> Mesh =
			Build(*this, MakeFloorWithSolid(HalfSize, 0.0, Wedge), Bounds);
		if (TestTrue(TEXT("Floor under the overhang builds"), Mesh.IsValid()))
		{
			TestTrue(
				TEXT("Floor under the overhang walkable"), IsFloorWalkable(*Mesh, FVector2D(UnderWedgeX, 0.0), 0.0));
		}
		FCustomNavSolidVolume Prism = Wedge;
		Prism.Planes.Reset();
		const TSharedPtr<FCustomNavRegionMesh, ESPMode::ThreadSafe> PrismMesh =
			Build(*this, MakeFloorWithSolid(HalfSize, 0.0, Prism), Bounds);
		if (TestTrue(TEXT("Floor under the box builds"), PrismMesh.IsValid()))
		{
			TestFalse(
				TEXT("Box removes the floor under it"), IsFloorWalkable(*PrismMesh, FVector2D(UnderWedgeX, 0.0), 0.0));
		}
	}
	return true;
}

#endif
