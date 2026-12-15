#include "Tests/CustomNavigationRuntimeTestEnv.h"
#include "Tests/CustomNavigationRuntimeTestGate.h"
#include "Tests/CustomNavigationRuntimeTestProcess.h"
#include "Tests/CustomNavigationRuntimeTestScene.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCustomNavRuntimeCrossShutdownTest, "CustomNavigation.Runtime.CrossShutdown", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeCrossShutdownTest::RunTest(const FString& Parameters)
{
	if (!FCustomNavRuntimeTestProcess::IsChild(*this))
	{
		return FCustomNavRuntimeTestProcess::Start(*this);
	}

	FCustomNavRuntimeTestEnv First(*this);
	FCustomNavRuntimeTestEnv Second(*this);
	if (!First.Init() || !Second.Init())
	{
		return FCustomNavRuntimeTestProcess::FinishChild(*this, false);
	}

	FCustomNavRuntimeTestGate& FirstGate = First.GetGate();
	FCustomNavRuntimeTestGate& SecondGate = Second.GetGate();
	FirstGate.HoldQueries();
	SecondGate.HoldQueries();
	FirstGate.StopRuntimeOnNextQuery(Second.GetRuntime());
	SecondGate.StopRuntimeOnNextQuery(First.GetRuntime());

	const FCustomNavPathSubmission Path =
		FCustomNavRuntimeTestScene::MakeCrossTilePath(FCustomNavRegionKey(TEXT("CrossShutdown")), FVector::ZeroVector);
	const FCustomNavRequestHandle FirstHandle = First.TestAccepted(TEXT("First"), First.GetRuntime().SubmitPath(Path));
	const FCustomNavRequestHandle SecondHandle =
		Second.TestAccepted(TEXT("Second"), Second.GetRuntime().SubmitPath(Path));
	const bool bAreHeld = FirstGate.WaitForHeldQuery() && SecondGate.WaitForHeldQuery();
	FirstGate.ReleaseQueries();
	SecondGate.ReleaseQueries();
	if (!TestTrue(TEXT("Both query workers entered their callbacks"), bAreHeld))
	{
		First.GetRuntime().Shutdown();
		Second.GetRuntime().Shutdown();
		return FCustomNavRuntimeTestProcess::FinishChild(*this, false);
	}

	const bool bDidStop = FirstGate.WaitForQueryShutdown() && SecondGate.WaitForQueryShutdown();
	TestTrue(TEXT("Both worker-initiated shutdowns returned"), bDidStop);
	First.GetRuntime().Shutdown();
	Second.GetRuntime().Shutdown();
	const ECustomNavPathStatus FirstStatus = First.WaitForPath(TEXT("First"), FirstHandle).Status;
	const ECustomNavPathStatus SecondStatus = Second.WaitForPath(TEXT("Second"), SecondHandle).Status;
	TestTrue(TEXT("First returned a terminal result"),
		FirstStatus == ECustomNavPathStatus::Cancelled || FirstStatus == ECustomNavPathStatus::MeshUnavailable);
	TestTrue(TEXT("Second returned a terminal result"),
		SecondStatus == ECustomNavPathStatus::Cancelled || SecondStatus == ECustomNavPathStatus::MeshUnavailable);
	return FCustomNavRuntimeTestProcess::FinishChild(*this, bDidStop);
}

#endif
