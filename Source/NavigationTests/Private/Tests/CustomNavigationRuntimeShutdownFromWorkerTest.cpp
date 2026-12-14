#include "Tests/CustomNavigationRuntimeShutdownCall.h"
#include "Tests/CustomNavigationRuntimeTestEnv.h"
#include "Tests/CustomNavigationRuntimeTestGate.h"
#include "Tests/CustomNavigationRuntimeTestProcess.h"
#include "Tests/CustomNavigationRuntimeTestScene.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCustomNavRuntimeShutdownFromQueryWorkerTest,
	"CustomNavigation.Runtime.ShutdownFromQueryWorker", FCustomNavRuntimeTestEnv::Flags)

bool FCustomNavRuntimeShutdownFromQueryWorkerTest::RunTest(const FString& Parameters)
{
	if (!FCustomNavRuntimeTestProcess::IsChild(*this))
	{
		return FCustomNavRuntimeTestProcess::Start(*this);
	}

	FCustomNavRuntimeTestEnv Env(*this);
	if (!Env.Init())
	{
		return FCustomNavRuntimeTestProcess::FinishChild(*this, false);
	}

	FCustomNavRuntime& Runtime = Env.GetRuntime();
	FCustomNavRuntimeTestGate& Gate = Env.GetGate();
	Gate.HoldQueries();
	Gate.StopRuntimeOnNextQuery(Runtime);
	const FCustomNavRegionKey Key(TEXT("ShutdownFromQueryWorker"));
	const FCustomNavPathSubmission Path = FCustomNavRuntimeTestScene::MakeCrossTilePath(Key, FVector::ZeroVector);
	const FCustomNavRequestHandle Handle = Env.TestAccepted(TEXT("Query"), Runtime.SubmitPath(Path));
	if (!TestTrue(TEXT("The query is held"), Gate.WaitForHeldQuery()))
	{
		return FCustomNavRuntimeTestProcess::FinishChild(*this, false);
	}

	FCustomNavRuntimeShutdownCall Call(Runtime);
	if (!TestTrue(TEXT("The external shutdown started"), Call.Start()))
	{
		return FCustomNavRuntimeTestProcess::FinishChild(*this, false);
	}

	// External Shutdown has closed admission, and its join still waits for the held callback.
	Env.TestCancelled(TEXT("Running query"), Env.WaitForPath(TEXT("Running query"), Handle));
	TestFalse(TEXT("External shutdown still waits for the callback"), Call.HasReturned());
	Gate.ReleaseQueries();
	const bool bHasStoppedFromWorker = Gate.WaitForQueryShutdown();
	TestTrue(TEXT("Shutdown returned on the query worker"), bHasStoppedFromWorker);
	Call.Join();
	TestTrue(TEXT("External shutdown joined the query worker"), Call.HasReturned());
	Env.TestRefused(TEXT("Query after shutdown"), Runtime.SubmitPath(Path), ECustomNavSubmitStatus::ShutDown);
	return FCustomNavRuntimeTestProcess::FinishChild(*this, bHasStoppedFromWorker);
}

#endif
