#include "Tests/CustomNavigationPathTestChecks.h"
#include "Tests/CustomNavigationPathTestEnv.h"
#include "Navigation/CustomNavigationHardcodedProvider.h"
#include "Navigation/CustomNavigationPathResult.h"
#include "Navigation/CustomNavigationWorldSubsystem.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavTallProjectionTest, "CustomNavigation.Path.TallRegionProjection", FCustomNavPathTestEnv::Flags)

bool FCustomNavTallProjectionTest::RunTest(const FString& Parameters)
{
	constexpr double HalfTileSize = 50.0;
	constexpr double HalfTileHeight = 50000.0;
	constexpr double HalfFloorSize = 40.0;
	constexpr double FloorHeight = 20000.0;
	constexpr double EndpointOffset = 20.0;
	constexpr float CellHeight = 1000.0f;
	constexpr float AgentHeight = 3000.0f;
	constexpr double HorizontalProjection = 1.0;
	constexpr double VerticalProjection = 2000.0;
	constexpr double MaxQuantizedCoordinate = TNumericLimits<uint16>::Max();
	constexpr double ExtremeHeightScale = 100000.0;
	constexpr double RegionSeparation = 300.0;
	FCustomNavPathTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	UCustomNavigationWorldSubsystem& Subsystem = Env.GetSubsystem();

	for (const double HeightScale : {1.0, ExtremeHeightScale})
	{
		const bool bIsExtreme = HeightScale == ExtremeHeightScale;
		const FVector Center(bIsExtreme ? RegionSeparation : 0.0, 0.0, 0.0);
		const double ScaledHalfHeight = HalfTileHeight * HeightScale;
		Env.GetProvider().AddPlane(Center + FVector(0.0, 0.0, FloorHeight * HeightScale), FVector2D(HalfFloorSize));
		FCustomNavRegionRequest Region;
		Region.WorldBounds = FBox::BuildAABB(Center, FVector(HalfTileSize, HalfTileSize, ScaledHalfHeight));
		Region.Settings.CellSize = 1.0f;
		Region.Settings.CellHeight = static_cast<float>(CellHeight * HeightScale);
		Region.Settings.AgentHeight = static_cast<float>(AgentHeight * HeightScale);
		Region.Settings.AgentRadius = 0.0f;
		Region.Settings.AgentMaxClimb = 0.0f;

		for (const bool bBuildDetailMesh : {false, true})
		{
			Region.Key = FCustomNavRegionKey(bIsExtreme ? TEXT("ExtremeProjection") : TEXT("TallProjection"),
				bBuildDetailMesh ? TEXT("DetailOn") : TEXT("DetailOff"));
			Region.Settings.bBuildDetailMesh = bBuildDetailMesh;
			const uint64 Revision = Subsystem.RequestRegionBuild(Region);
			Env.BuildUntilIdle();
			const FCustomNavRegionMeshPtr Mesh = Subsystem.GetPublishedRegion(Region.Key);
			const FString Label = Region.Key.ToString();
			if (!TestTrue(*FString::Printf(TEXT("%s: region published"), *Label),
					Mesh.IsValid() && !Mesh->PolyVertices.IsEmpty()))
			{
				continue;
			}

			const double SurfaceHeight = Mesh->PolyVertices[0].Z;
			const double QuantizedHeight = (SurfaceHeight - Region.WorldBounds.Min.Z) / Region.Settings.CellSize;
			const double Threshold = bIsExtreme ? static_cast<double>(MAX_int32) : MaxQuantizedCoordinate;
			TestTrue(*FString::Printf(TEXT("%s: surface exceeds the unchecked conversion range"), *Label),
				QuantizedHeight > Threshold);
			FCustomNavPathRequest Request = FCustomNavPathTestEnv::MakePathRequest(Region.Key,
				Center + FVector(-EndpointOffset, 0.0, SurfaceHeight),
				Center + FVector(EndpointOffset, 0.0, SurfaceHeight));
			Request.ProjectionExtent = FVector(HorizontalProjection, HorizontalProjection, VerticalProjection);
			const FCustomNavPathResult Result = Subsystem.FindPath(Request);
			FCustomNavPathTestChecks::TestCompleteRoute(*this, Label, Result, Request);
			TestEqual(*FString::Printf(TEXT("%s: searched the new revision"), *Label), Result.Revision, Revision);
		}
	}
	return true;
}

#endif
