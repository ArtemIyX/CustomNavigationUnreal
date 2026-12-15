#include "Tests/CustomNavigationRuntimeShutdownCall.h"
#include "Tests/CustomNavigationRuntimeTestEnv.h"
#include "Tests/CustomNavigationRuntimeTestGate.h"
#include "Tests/CustomNavigationRuntimeTestProcess.h"
#include "Tests/CustomNavigationRuntimeTestScene.h"

#if WITH_DEV_AUTOMATION_TESTS

class FCustomNavParallelQueryFixture
{
public:
	static bool HoldWorkers(FAutomationTestBase& Test, FCustomNavRuntimeTestEnv& Env,
		const FCustomNavPathSubmission& Path, int32 NumHeld, TArray<FCustomNavRequestHandle>& OutHandles)
	{
		Env.GetGate().HoldQueries();
		for (int32 Index = 0; Index < NumHeld; ++Index)
		{
			const FCustomNavSubmitResult Result = Env.GetRuntime().SubmitPath(Path);
			if (!Test.TestTrue(TEXT("Held path accepted"), Result.IsAccepted()))
			{
				return false;
			}
			OutHandles.Add(Result.Handle);
			// Wait for each worker before submitting again so auto-reset notifications cannot coalesce.
			if (!Test.TestTrue(TEXT("Another worker reached the query gate"), Env.GetGate().WaitForHeldQuery()))
			{
				return false;
			}
		}
		return true;
	}
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavParallelQueryAccountingTest,
	"CustomNavigation.Runtime.ParallelQueryAccounting", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavParallelQueryAccountingTest::RunTest(const FString& Parameters)
{
	const FCustomNavRegionKey Key(TEXT("ParallelAccounting"));
	const FVector Center = FVector::ZeroVector;
	const FCustomNavRegionBuildRequest Region = FCustomNavRuntimeTestScene::MakeFloorRegion(Key, Center);
	const FCustomNavPathSubmission Path = FCustomNavRuntimeTestScene::MakeCrossTilePath(Key, Center);
	FCustomNavRuntimeTestEnv Serial(*this);
	if (!Serial.InitSerial() || !Serial.BuildRegion(Region).IsValid())
	{
		return false;
	}
	const FCustomNavPathResult Reference = Serial.FindPath(TEXT("Serial route"), Path);
	if (!TestEqual(TEXT("Serial reference completed"), Reference.Status, ECustomNavPathStatus::Complete))
	{
		return false;
	}

	FCustomNavRuntimeConfig Config;
	Config.NumQueryWorkers = 2;
	Config.MaxPathResultBytes =
		Config.NumQueryWorkers * FCustomNavRuntimeConfig::EstimatePathResultBytes(Path.Request.Limits.MaxWaypoints);
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init(Config) || !Env.BuildRegion(Region).IsValid())
	{
		return false;
	}
	FCustomNavRuntime& Runtime = Env.GetRuntime();
	TArray<FCustomNavRequestHandle> Held;
	if (!FCustomNavParallelQueryFixture::HoldWorkers(*this, Env, Path, Config.NumQueryWorkers, Held))
	{
		return false;
	}

	TestTrue(TEXT("Cancel the first in-flight path"), Runtime.Cancel(Held[0]));
	Env.TestCancelled(TEXT("Cancelled result can be collected while its worker is held"),
		Env.WaitForPath(TEXT("First held"), Held[0]));
	TestEqual(TEXT("Cancellation keeps both in-flight charges"), Runtime.GetStats().PathResultBytes,
		Config.MaxPathResultBytes);
	Env.TestRefused(TEXT("A third path cannot use the cancelled worker's reservation"), Runtime.SubmitPath(Path),
		ECustomNavSubmitStatus::QueueFull);

	const FCustomNavRegionMeshPtr Replacement = Env.BuildRegion(Region);
	Env.GetGate().ReleaseQueries();
	const FCustomNavPathResult Stale = Env.WaitForPath(TEXT("Second held"), Held[1]);
	TestEqual(TEXT("The other worker's old snapshot is stale"), Stale.Status, ECustomNavPathStatus::MeshUnavailable);
	const FCustomNavPathResult Current = Env.FindPath(TEXT("Current route"), Path);
	TestEqual(TEXT("A later query resolves on the replacement"), Current.Status, Reference.Status);
	TestTrue(TEXT("Parallel and serial queries produce identical waypoints"), Current.Waypoints == Reference.Waypoints);
	TestTrue(TEXT("A later query reports the replacement revision"),
		Replacement.IsValid() && Current.Revision == Replacement->Revision);
	Runtime.Shutdown();
	Env.TestNothingHeld(TEXT("All in-flight reservations drained"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavParallelQueryShutdownTest, "CustomNavigation.Runtime.ParallelQueryShutdown",
	FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavParallelQueryShutdownTest::RunTest(const FString& Parameters)
{
	if (!FCustomNavRuntimeTestProcess::IsChild(*this))
	{
		return FCustomNavRuntimeTestProcess::Start(*this);
	}

	const FCustomNavRegionKey Key(TEXT("ParallelShutdown"));
	const FVector Center = FVector::ZeroVector;
	const FCustomNavRuntimeConfig Config;
	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init(Config) || !Env.BuildRegion(FCustomNavRuntimeTestScene::MakeFloorRegion(Key, Center)).IsValid())
	{
		return FCustomNavRuntimeTestProcess::FinishChild(*this, false);
	}
	const FCustomNavPathSubmission Path = FCustomNavRuntimeTestScene::MakeCrossTilePath(Key, Center);
	TArray<FCustomNavRequestHandle> Held;
	if (!FCustomNavParallelQueryFixture::HoldWorkers(*this, Env, Path, Config.NumQueryWorkers, Held))
	{
		return FCustomNavRuntimeTestProcess::FinishChild(*this, false);
	}

	FCustomNavRuntimeShutdownCall Shutdown(Env.GetRuntime());
	if (!TestTrue(TEXT("External shutdown started"), Shutdown.Start()))
	{
		Env.GetGate().ReleaseQueries();
		return FCustomNavRuntimeTestProcess::FinishChild(*this, false);
	}
	for (const FCustomNavRequestHandle& Handle : Held)
	{
		Env.TestCancelled(TEXT("Shutdown cancelled a held worker"), Env.WaitForPath(TEXT("Parallel shutdown"), Handle));
	}
	TestFalse(TEXT("External shutdown waits while the query workers are held"), Shutdown.HasReturned());
	Env.GetGate().ReleaseQueries();
	Shutdown.Join();
	Env.TestNothingHeld(TEXT("Parallel shutdown drained all worker reservations"));
	return FCustomNavRuntimeTestProcess::FinishChild(*this, true);
}

#endif
