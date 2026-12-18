// Created by Stalker7274

#include "Tests/CustomNavigationRaycastTestChecks.h"
#include "Tests/CustomNavigationSpatialTestScene.h"

#if WITH_DEV_AUTOMATION_TESTS

FCustomNavRaycastTestChecks::FCustomNavRaycastTestChecks(FAutomationTestBase& InTest)
	: Test(InTest)
{
}

void FCustomNavRaycastTestChecks::TestClear(const FString& What, const FCustomNavRaycastResult& Result,
	const FCustomNavRaycastRequest& Request, const uint64 Revision) const
{
	TestSucceeded(What, Result, Revision);
	Test.TestFalse(FString::Printf(TEXT("%s: clear"), *What), Result.bIsBlocked != 0);
	Test.TestEqual(FString::Printf(TEXT("%s: whole way"), *What), Result.Fraction, 1.0);
	Test.TestTrue(FString::Printf(TEXT("%s: no normal"), *What), Result.HitNormal.IsZero());
	Test.TestEqual(FString::Printf(TEXT("%s: ends below the target"), *What),
		FVector::Dist2D(Result.Location, Request.End), 0.0, LocationTolerance);
}

void FCustomNavRaycastTestChecks::TestBlockedAtX(const FString& What, const FCustomNavRaycastResult& Result,
	const FCustomNavRaycastRequest& Request, const uint64 Revision, const double BoundaryX) const
{
	TestSucceeded(What, Result, Revision);
	Test.TestTrue(FString::Printf(TEXT("%s: blocked"), *What), Result.bIsBlocked != 0);
	Test.TestEqual(FString::Printf(TEXT("%s: at the boundary %s"), *What, *Result.Location.ToString()),
		Result.Location.X, BoundaryX, FCustomNavSpatialTestScene::EdgeTolerance);
	const double Length = Request.End.X - Request.Start.Location.X;
	Test.TestEqual(FString::Printf(TEXT("%s: fraction of the location"), *What), Result.Fraction,
		(Result.Location.X - Request.Start.Location.X) / Length, FractionTolerance);
	const FVector Direction = (Request.End - Request.Start.Location).GetSafeNormal2D();
	Test.TestTrue(FString::Printf(TEXT("%s: normal toward the start %s"), *What, *Result.HitNormal.ToString()),
		FVector::DotProduct(Result.HitNormal, Direction) < -MinNormalFacing);
	Test.TestEqual(FString::Printf(TEXT("%s: horizontal normal"), *What), Result.HitNormal.Z, 0.0);
}

void FCustomNavRaycastTestChecks::TestFailed(const FString& What, const FCustomNavRaycastResult& Result,
	const ECustomNavQueryStatus Expected, const uint64 Revision) const
{
	Test.TestEqual(FString::Printf(TEXT("%s: status"), *What), Result.Status, Expected);
	Test.TestTrue(FString::Printf(TEXT("%s: revision"), *What), Result.Revision == Revision);
	Test.TestFalse(FString::Printf(TEXT("%s: no end polygon"), *What), Result.EndPolygon.IsSet());
}

void FCustomNavRaycastTestChecks::TestFromPolygon(
	const FString& What, const FCustomNavRaycastResult& Result, const FCustomNavPolygonRef& StartPolygon) const
{
	TestSucceeded(What, Result, StartPolygon.Revision);
	Test.TestTrue(FString::Printf(TEXT("%s: from the given polygon"), *What), Result.StartPolygon == StartPolygon);
	Test.TestTrue(FString::Printf(TEXT("%s: within the ray"), *What), Result.Fraction >= 0.0 && Result.Fraction <= 1.0);
}

void FCustomNavRaycastTestChecks::TestSucceeded(
	const FString& What, const FCustomNavRaycastResult& Result, const uint64 Revision) const
{
	Test.TestEqual(FString::Printf(TEXT("%s: status"), *What), Result.Status, ECustomNavQueryStatus::Success);
	Test.TestTrue(FString::Printf(TEXT("%s: revision"), *What), Result.Revision == Revision);
	Test.TestTrue(FString::Printf(TEXT("%s: polygons of the revision"), *What),
		Result.StartPolygon.Revision == Revision && Result.EndPolygon.Revision == Revision
			&& Result.StartPolygon.IsSet() && Result.EndPolygon.IsSet());
}

#endif
