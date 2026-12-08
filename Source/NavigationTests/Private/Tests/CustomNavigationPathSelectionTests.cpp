// Created by Stalker7274

#include "Tests/CustomNavigationPathTestChecks.h"
#include "Tests/CustomNavigationPathTestEnv.h"
#include "Navigation/CustomNavigationHardcodedProvider.h"
#include "Navigation/CustomNavigationPathResult.h"
#include "Navigation/CustomNavigationWorldSubsystem.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

// ---------------------------------------------------------------------------------------------------------------------
// Meshes with and without the detail mesh are both queryable
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavPathDetailModesTest, "CustomNavigation.Path.DetailModes", FCustomNavPathTestEnv::Flags)

bool FCustomNavPathDetailModesTest::RunTest(const FString& Parameters)
{
	FCustomNavPathTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	const FVector Center = FVector::ZeroVector;
	Env.AddDefaultScene(Center);
	const FBox Blocker = FCustomNavPathTestEnv::GetDefaultSceneBlocker(Center);
	const TArray<bool> DetailModes = {true, false};
	for (const bool bBuildDetailMesh : DetailModes)
	{
		const FCustomNavRegionKey Key(bBuildDetailMesh ? TEXT("DetailOn") : TEXT("DetailOff"), TEXT("Default"));
		FCustomNavBuildSettings Settings;
		Settings.bBuildDetailMesh = bBuildDetailMesh;
		if (!Env.BuildRegion(Key, Center, Settings))
		{
			continue;
		}
		const FCustomNavRegionMeshPtr Mesh = Env.GetSubsystem().GetPublishedRegion(Key);
		TestEqual(*FString::Printf(TEXT("%s: detail triangles match the setting"), *Key.ToString()),
			Mesh->DetailTriangles.Num() > 0, bBuildDetailMesh);
		const FCustomNavPathRequest Request = FCustomNavPathTestEnv::MakePathRequest(Key,
			FCustomNavPathTestEnv::GetDefaultSceneStart(Center), FCustomNavPathTestEnv::GetDefaultSceneGoal(Center));
		const FCustomNavPathResult Result = Env.GetSubsystem().FindPath(Request);
		FCustomNavPathTestChecks::TestCompleteRoute(*this, Key.ToString(), Result, Request);
		TestEqual(*FString::Printf(TEXT("%s: revision"), *Key.ToString()), Result.Revision, Mesh->Revision);
		TestFalse(*FString::Printf(TEXT("%s: route does not cross the block"), *Key.ToString()),
			FCustomNavPathTestChecks::DoesRouteCross(Result.Waypoints, Blocker));
	}
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// The request picks the region and agent profile, and the result names the revision it searched
// ---------------------------------------------------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavPathSelectionTest, "CustomNavigation.Path.Selection", FCustomNavPathTestEnv::Flags)

bool FCustomNavPathSelectionTest::RunTest(const FString& Parameters)
{
	constexpr double FloorHalfSize = 800.0;
	/** Inside the floor edge eroded for the small agent, outside the one eroded for the large agent. */
	constexpr double NearEdgeX = 700.0;
	constexpr double FarRegionOffsetX = 5000.0;
	constexpr float LargeAgentRadius = 200.f;
	constexpr float ChangedSmallAgentRadius = 40.f;
	FCustomNavPathTestEnv Env(*this);
	if (!Env.Init())
	{
		return false;
	}
	UCustomNavigationWorldSubsystem& Subsystem = Env.GetSubsystem();
	const FVector NearCenter = FVector::ZeroVector;
	const FVector FarCenter(FarRegionOffsetX, 0.0, 0.0);
	Env.GetProvider().AddPlane(NearCenter, FVector2D(FloorHalfSize));
	Env.GetProvider().AddPlane(FarCenter, FVector2D(FloorHalfSize));
	const FCustomNavRegionKey Small(TEXT("Near"), TEXT("Small"));
	const FCustomNavRegionKey Large(TEXT("Near"), TEXT("Large"));
	const FCustomNavRegionKey Far(TEXT("Far"), TEXT("Small"));
	FCustomNavBuildSettings LargeSettings;
	LargeSettings.AgentRadius = LargeAgentRadius;
	if (!Env.BuildRegion(Small, NearCenter, FCustomNavBuildSettings())
		|| !Env.BuildRegion(Large, NearCenter, LargeSettings)
		|| !Env.BuildRegion(Far, FarCenter, FCustomNavBuildSettings()))
	{
		return false;
	}

	const FVector NearStart = NearCenter - FVector(NearEdgeX, 0.0, 0.0);
	const FCustomNavPathRequest SmallRequest = FCustomNavPathTestEnv::MakePathRequest(Small, NearStart, NearCenter);
	const FCustomNavPathResult SmallResult = Subsystem.FindPath(SmallRequest);
	FCustomNavPathTestChecks::TestCompleteRoute(*this, TEXT("Small agent near the edge"), SmallResult, SmallRequest);
	TestEqual(TEXT("Small agent: revision"), SmallResult.Revision, Subsystem.GetRegionStatus(Small).PublishedRevision);

	const FCustomNavPathRequest LargeRequest = FCustomNavPathTestEnv::MakePathRequest(Large, NearStart, NearCenter);
	FCustomNavPathTestChecks::TestFailure(
		*this, TEXT("Large agent near the edge"), Subsystem.FindPath(LargeRequest), ECustomNavPathStatus::StartOffMesh);

	const FCustomNavPathRequest WrongRegion = FCustomNavPathTestEnv::MakePathRequest(Far, NearStart, NearCenter);
	FCustomNavPathTestChecks::TestFailure(*this, TEXT("Endpoints outside the selected region"),
		Subsystem.FindPath(WrongRegion), ECustomNavPathStatus::StartOffMesh);

	const FCustomNavPathRequest FarRequest =
		FCustomNavPathTestEnv::MakePathRequest(Far, FarCenter - FVector(NearEdgeX, 0.0, 0.0), FarCenter);
	FCustomNavPathTestChecks::TestCompleteRoute(*this, TEXT("Far region"), Subsystem.FindPath(FarRequest), FarRequest);

	const FCustomNavRegionKey Missing(TEXT("Missing"), TEXT("Small"));
	const FCustomNavPathRequest MissingRequest = FCustomNavPathTestEnv::MakePathRequest(Missing, NearStart, NearCenter);
	FCustomNavPathTestChecks::TestFailure(
		*this, TEXT("Unknown region"), Subsystem.FindPath(MissingRequest), ECustomNavPathStatus::MeshUnavailable);
	const FCustomNavRegionKey MissingProfile(TEXT("Near"), TEXT("Missing"));
	const FCustomNavPathRequest MissingProfileRequest =
		FCustomNavPathTestEnv::MakePathRequest(MissingProfile, NearStart, NearCenter);
	FCustomNavPathTestChecks::TestFailure(*this, TEXT("Unknown profile"), Subsystem.FindPath(MissingProfileRequest),
		ECustomNavPathStatus::MeshUnavailable);

	// Rebuilding one profile moves only its revision; the result always names the mesh it searched.
	FCustomNavBuildSettings ChangedSettings;
	ChangedSettings.AgentRadius = ChangedSmallAgentRadius;
	const uint64 LargeRevision = Subsystem.GetRegionStatus(Large).PublishedRevision;
	if (!Env.BuildRegion(Small, NearCenter, ChangedSettings))
	{
		return false;
	}
	const FCustomNavPathResult Rebuilt = Subsystem.FindPath(SmallRequest);
	TestEqual(TEXT("Rebuilt small agent: complete"), Rebuilt.Status, ECustomNavPathStatus::Complete);
	TestTrue(TEXT("Rebuilt small agent: newer revision"), Rebuilt.Revision > SmallResult.Revision);
	TestEqual(TEXT("Rebuilt small agent: published revision"), Rebuilt.Revision,
		Subsystem.GetRegionStatus(Small).PublishedRevision);
	TestEqual(
		TEXT("Large agent: revision unchanged"), Subsystem.GetRegionStatus(Large).PublishedRevision, LargeRevision);
	return true;
}

#endif
