// Created by Stalker7274

#include "Tests/CustomNavigationSpatialTestClient.h"
#include "Tests/CustomNavigationSpatialTestScene.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"

#if WITH_DEV_AUTOMATION_TESTS

FCustomNavSpatialTestClient::FCustomNavSpatialTestClient(FAutomationTestBase& InTest, FCustomNavRuntime& InRuntime)
	: Test(InTest)
	, Runtime(InRuntime)
{
}

template <typename TCompletion>
decltype(TCompletion::Result) FCustomNavSpatialTestClient::WaitFor(
	const FString& What, const FCustomNavRequestHandle& Handle, const FCollect<TCompletion> Collect) const
{
	TArray<FCustomNavRequestHandle> Pending = {Handle};
	TArray<TCompletion> Completions;
	const double Deadline = FPlatformTime::Seconds() + TimeoutSeconds;
	(Runtime.*Collect)(Pending, Completions);
	while (!Pending.IsEmpty() && WaitForPoll(What, Deadline))
	{
		(Runtime.*Collect)(Pending, Completions);
	}
	const bool bHasResult = Test.TestEqual(FString::Printf(TEXT("%s: one result"), *What), Completions.Num(), 1);
	if (!bHasResult)
	{
		return decltype(TCompletion::Result)();
	}
	Test.TestTrue(FString::Printf(TEXT("%s: result of its handle"), *What), Completions[0].Handle == Handle);
	return MoveTemp(Completions[0].Result);
}

template <typename TCompletion>
void FCustomNavSpatialTestClient::TestDropped(
	const FString& What, const FCustomNavRequestHandle& Handle, const FCollect<TCompletion> Collect) const
{
	TArray<FCustomNavRequestHandle> Handles = {Handle};
	TArray<TCompletion> Completions;
	(Runtime.*Collect)(Handles, Completions);
	Test.TestTrue(FString::Printf(TEXT("%s: nothing taken"), *What), Completions.IsEmpty());
	Test.TestTrue(FString::Printf(TEXT("%s: handle dropped"), *What), Handles.IsEmpty());
}

FCustomNavProjectionResult FCustomNavSpatialTestClient::Project(
	const FString& What, const FCustomNavProjectionRequest& Request) const
{
	return WaitForProjection(What, SubmitProjection(What, Request));
}

FCustomNavRaycastResult FCustomNavSpatialTestClient::Raycast(
	const FString& What, const FCustomNavRaycastRequest& Request) const
{
	return WaitForRaycast(What, SubmitRaycast(What, Request));
}

FCustomNavReachabilityResult FCustomNavSpatialTestClient::FindReachable(
	const FString& What, const FCustomNavReachabilityRequest& Request) const
{
	return WaitForReachability(What, SubmitReachability(What, Request));
}

FCustomNavRequestHandle FCustomNavSpatialTestClient::SubmitProjection(
	const FString& What, const FCustomNavProjectionRequest& Request) const
{
	FCustomNavProjectionSubmission Submission;
	Submission.Request = Request;
	return TestAccepted(What, Runtime.SubmitProjection(Submission));
}

FCustomNavRequestHandle FCustomNavSpatialTestClient::SubmitRaycast(
	const FString& What, const FCustomNavRaycastRequest& Request) const
{
	FCustomNavRaycastSubmission Submission;
	Submission.Request = Request;
	return TestAccepted(What, Runtime.SubmitRaycast(Submission));
}

FCustomNavRequestHandle FCustomNavSpatialTestClient::SubmitReachability(
	const FString& What, const FCustomNavReachabilityRequest& Request) const
{
	FCustomNavReachabilitySubmission Submission;
	Submission.Request = Request;
	return TestAccepted(What, Runtime.SubmitReachability(Submission));
}

FCustomNavProjectionResult FCustomNavSpatialTestClient::WaitForProjection(
	const FString& What, const FCustomNavRequestHandle& Handle) const
{
	return WaitFor<FCustomNavProjectionCompletion>(What, Handle, &FCustomNavRuntime::CollectProjections);
}

FCustomNavRaycastResult FCustomNavSpatialTestClient::WaitForRaycast(
	const FString& What, const FCustomNavRequestHandle& Handle) const
{
	return WaitFor<FCustomNavRaycastCompletion>(What, Handle, &FCustomNavRuntime::CollectRaycasts);
}

FCustomNavReachabilityResult FCustomNavSpatialTestClient::WaitForReachability(
	const FString& What, const FCustomNavRequestHandle& Handle) const
{
	return WaitFor<FCustomNavReachabilityCompletion>(What, Handle, &FCustomNavRuntime::CollectReachability);
}

bool FCustomNavSpatialTestClient::WaitUntilFinished(const FString& What, const FCustomNavRequestHandle& Handle) const
{
	const double Deadline = FPlatformTime::Seconds() + TimeoutSeconds;
	while (!Runtime.IsPathFinishedForTesting(Handle))
	{
		if (!WaitForPoll(What, Deadline))
		{
			return false;
		}
	}
	return true;
}

void FCustomNavSpatialTestClient::TestUnavailable(const FString& What, const FCustomNavProjectionResult& Result) const
{
	TestEmptyStatus(What, Result.Status, Result.Revision, ECustomNavQueryStatus::MeshUnavailable);
	Test.TestFalse(FString::Printf(TEXT("%s: no polygon"), *What), Result.Polygon.IsSet());
}

void FCustomNavSpatialTestClient::TestUnavailable(const FString& What, const FCustomNavRaycastResult& Result) const
{
	TestEmptyStatus(What, Result.Status, Result.Revision, ECustomNavQueryStatus::MeshUnavailable);
	Test.TestFalse(FString::Printf(TEXT("%s: no end polygon"), *What), Result.EndPolygon.IsSet());
}

void FCustomNavSpatialTestClient::TestUnavailable(const FString& What, const FCustomNavReachabilityResult& Result) const
{
	TestEmptyStatus(What, Result.Status, Result.Revision, ECustomNavQueryStatus::MeshUnavailable);
	Test.TestEqual(FString::Printf(TEXT("%s: no polygons"), *What), Result.Polygons.Num(), 0);
	Test.TestEqual(FString::Printf(TEXT("%s: no storage"), *What), Result.Polygons.Max(), 0);
}

void FCustomNavSpatialTestClient::TestCancelled(const FString& What, const FCustomNavProjectionResult& Result) const
{
	TestEmptyStatus(What, Result.Status, Result.Revision, ECustomNavQueryStatus::Cancelled);
	Test.TestFalse(FString::Printf(TEXT("%s: no polygon"), *What), Result.Polygon.IsSet());
}

void FCustomNavSpatialTestClient::TestCancelled(const FString& What, const FCustomNavRaycastResult& Result) const
{
	TestEmptyStatus(What, Result.Status, Result.Revision, ECustomNavQueryStatus::Cancelled);
	Test.TestFalse(FString::Printf(TEXT("%s: no end polygon"), *What), Result.EndPolygon.IsSet());
}

void FCustomNavSpatialTestClient::TestCancelled(const FString& What, const FCustomNavReachabilityResult& Result) const
{
	TestEmptyStatus(What, Result.Status, Result.Revision, ECustomNavQueryStatus::Cancelled);
	Test.TestEqual(FString::Printf(TEXT("%s: no polygons"), *What), Result.Polygons.Num(), 0);
}

void FCustomNavSpatialTestClient::TestProjected(const FString& What, const FCustomNavProjectionResult& Result,
	const FCustomNavProjectionRequest& Request, const uint64 Revision, const double SurfaceZ) const
{
	// Rounding of the precise point to a float routing point may move it by a fraction of a centimetre.
	constexpr double BoxTolerance = 0.01;
	Test.TestEqual(FString::Printf(TEXT("%s: status"), *What), Result.Status, ECustomNavQueryStatus::Success);
	Test.TestTrue(FString::Printf(TEXT("%s: revision"), *What), Result.Revision == Revision);
	Test.TestTrue(FString::Printf(TEXT("%s: polygon of the revision"), *What),
		Result.Polygon.IsSet() && Result.Polygon.Revision == Revision);
	const FVector Offset = (Result.Location - Request.Point).GetAbs();
	Test.TestTrue(FString::Printf(TEXT("%s: inside the box %s"), *What, *Result.Location.ToString()),
		Offset.X <= Request.Extent.X + BoxTolerance && Offset.Y <= Request.Extent.Y + BoxTolerance
			&& Offset.Z <= Request.Extent.Z + BoxTolerance);
	Test.TestEqual(FString::Printf(TEXT("%s: on the surface"), *What), Result.Location.Z, SurfaceZ,
		FCustomNavSpatialTestScene::HeightTolerance);
}

void FCustomNavSpatialTestClient::TestReachableOrder(
	const FString& What, const FCustomNavReachabilityResult& Result, const uint64 Revision, const float MaxCost) const
{
	const TArray<FCustomNavReachablePolygon>& Polygons = Result.Polygons;
	if (!Test.TestTrue(FString::Printf(TEXT("%s: polygons found"), *What), Polygons.Num() > 0))
	{
		return;
	}
	Test.TestTrue(
		FString::Printf(TEXT("%s: the start comes first"), *What), Polygons[0].Polygon == Result.StartPolygon);
	Test.TestEqual(FString::Printf(TEXT("%s: the start costs nothing"), *What), Polygons[0].Cost, 0.f);
	int32 NumOutOfOrder = 0;
	int32 NumOverBudget = 0;
	int32 NumOtherRevision = 0;
	TSet<FCustomNavPolygonRef> Unique;
	Unique.Reserve(Polygons.Num());
	for (int32 Index = 0; Index < Polygons.Num(); ++Index)
	{
		const FCustomNavReachablePolygon& Polygon = Polygons[Index];
		NumOutOfOrder += Index > 0 && Polygon.Cost < Polygons[Index - 1].Cost ? 1 : 0;
		NumOverBudget += Polygon.Cost > MaxCost ? 1 : 0;
		NumOtherRevision += Polygon.Polygon.Revision != Revision ? 1 : 0;
		Unique.Add(Polygon.Polygon);
	}
	Test.TestEqual(FString::Printf(TEXT("%s: costs never decrease"), *What), NumOutOfOrder, 0);
	Test.TestEqual(FString::Printf(TEXT("%s: costs within the budget"), *What), NumOverBudget, 0);
	Test.TestEqual(FString::Printf(TEXT("%s: polygons of the searched revision"), *What), NumOtherRevision, 0);
	Test.TestEqual(FString::Printf(TEXT("%s: every polygon once"), *What), Unique.Num(), Polygons.Num());
}

FCustomNavRequestHandle FCustomNavSpatialTestClient::TestAccepted(
	const FString& What, const FCustomNavSubmitResult& Result) const
{
	Test.TestEqual(FString::Printf(TEXT("%s: accepted"), *What), Result.Status, ECustomNavSubmitStatus::Accepted);
	Test.TestTrue(FString::Printf(TEXT("%s: has a handle"), *What), Result.Handle.IsValid());
	return Result.Handle;
}

bool FCustomNavSpatialTestClient::WaitForPoll(const FString& What, const double Deadline) const
{
	if (FPlatformTime::Seconds() > Deadline)
	{
		Test.AddError(FString::Printf(TEXT("%s: timed out"), *What));
		return false;
	}
	FPlatformProcess::Sleep(PollSeconds);
	return true;
}

void FCustomNavSpatialTestClient::TestRefusedByWorker(
	const FString& What, const ECustomNavQueryStatus Status, const uint64 Revision) const
{
	TestEmptyStatus(What, Status, Revision, ECustomNavQueryStatus::InvalidInput);
}

void FCustomNavSpatialTestClient::TestProjectionIgnored(
	const FString& What, const FCustomNavRequestHandle& Handle) const
{
	TestDropped<FCustomNavPathCompletion>(
		FString::Printf(TEXT("%s by CollectPaths"), *What), Handle, &FCustomNavRuntime::CollectPaths);
	TestDropped<FCustomNavRaycastCompletion>(
		FString::Printf(TEXT("%s by CollectRaycasts"), *What), Handle, &FCustomNavRuntime::CollectRaycasts);
	TestDropped<FCustomNavReachabilityCompletion>(
		FString::Printf(TEXT("%s by CollectReachability"), *What), Handle, &FCustomNavRuntime::CollectReachability);
	TestDropped<FCustomNavBuildCompletion>(
		FString::Printf(TEXT("%s by CollectBuilds"), *What), Handle, &FCustomNavRuntime::CollectBuilds);
}

void FCustomNavSpatialTestClient::TestEmptyStatus(const FString& What, const ECustomNavQueryStatus Status,
	const uint64 Revision, const ECustomNavQueryStatus Expected) const
{
	Test.TestEqual(FString::Printf(TEXT("%s: status"), *What), Status, Expected);
	Test.TestTrue(FString::Printf(TEXT("%s: no revision"), *What), Revision == 0);
}

#endif
