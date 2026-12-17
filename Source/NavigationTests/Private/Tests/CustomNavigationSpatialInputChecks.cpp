// Created by Stalker7274

#include "Tests/CustomNavigationSpatialInputChecks.h"
#include "Data/CustomNavigationConstants.h"
#include "Tests/CustomNavigationRuntimeTestEnv.h"
#include "Tests/CustomNavigationSpatialTestQueries.h"
#include <limits>

#if WITH_DEV_AUTOMATION_TESTS

FCustomNavSpatialInputChecks::FCustomNavSpatialInputChecks(
	const FCustomNavRuntimeTestEnv& InEnv, const FCustomNavSpatialTestQueries& InQueries)
	: Env(InEnv)
	, Queries(InQueries)
{
}

void FCustomNavSpatialInputChecks::TestProjections() const
{
	FCustomNavProjectionRequest Request = Queries.Projection;
	Request.Key = FCustomNavRegionKey();
	TestRefused(TEXT("Projection without a region"), Request);
	Request = Queries.Projection;
	Request.Point.X = std::numeric_limits<double>::quiet_NaN();
	TestRefused(TEXT("Projection of NaN"), Request);
	Request = Queries.Projection;
	Request.Extent.Y = 0.0;
	TestRefused(TEXT("Projection with a flat box"), Request);
	Request = Queries.Projection;
	Request.Extent.Z = FCustomNavPathRequest::MaxProjectionExtent * 2.0;
	TestRefused(TEXT("Projection with a huge box"), Request);
}

void FCustomNavSpatialInputChecks::TestRaycasts() const
{
	FCustomNavRaycastRequest Request = Queries.Raycast;
	Request.MaxVisitedPolygons = 0;
	TestRefused(TEXT("Raycast without polygons"), Request);
	Request.MaxVisitedPolygons = FCustomNavRaycastRequest::MaxVisitedPolygonsLimit + 1;
	TestRefused(TEXT("Raycast with too many polygons"), Request);
	Request = Queries.Raycast;
	Request.End.Y = std::numeric_limits<double>::quiet_NaN();
	TestRefused(TEXT("Raycast toward NaN"), Request);
	Request = Queries.Raycast;
	Request.Start.ProjectionExtent = FVector::ZeroVector;
	TestRefused(TEXT("Raycast with an empty start box"), Request);
}

void FCustomNavSpatialInputChecks::TestReachability() const
{
	FCustomNavReachabilityRequest Request = Queries.Reachability;
	Request.MaxCost = -1.f;
	TestRefused(TEXT("Negative budget"), Request);
	Request.MaxCost = std::numeric_limits<float>::infinity();
	TestRefused(TEXT("Infinite budget"), Request);
	Request = Queries.Reachability;
	Request.Limits.MaxSearchNodes = FCustomNavReachabilityLimits::MinSearchNodes - 1;
	TestRefused(TEXT("Too few search nodes"), Request);
	Request = Queries.Reachability;
	Request.Limits.MaxPolygons = 0;
	TestRefused(TEXT("No output"), Request);
	Request = Queries.Reachability;
	Request.Start.Location.Z = std::numeric_limits<double>::quiet_NaN();
	TestRefused(TEXT("Start at NaN"), Request);
}

void FCustomNavSpatialInputChecks::TestAreaCosts() const
{
	TestRefused(TEXT("Cost of the null area"), WithAreaCost(CustomNavigation::Area::Null, 1.f));
	TestRefused(TEXT("Cost of an area above the last"), WithAreaCost(CustomNavigation::Area::Max + 1, 1.f));
	TestRefused(TEXT("Zero cost"), WithAreaCost(CustomNavigation::Area::Walkable, 0.f));
	TestRefused(
		TEXT("Infinite cost"), WithAreaCost(CustomNavigation::Area::Walkable, std::numeric_limits<float>::infinity()));
	FCustomNavReachabilityRequest Request = Queries.Reachability;
	Request.AreaCosts.Init(FCustomNavAreaCost(), FCustomNavReachabilityRequest::MaxAreaCosts + 1);
	TestRefused(TEXT("More costs than areas"), Request);
}

void FCustomNavSpatialInputChecks::TestRefused(const FString& What, const FCustomNavProjectionRequest& Request) const
{
	FCustomNavProjectionSubmission Submission;
	Submission.Request = Request;
	Env.TestRefused(What, Env.GetRuntime().SubmitProjection(Submission), ECustomNavSubmitStatus::InvalidInput);
}

void FCustomNavSpatialInputChecks::TestRefused(const FString& What, const FCustomNavRaycastRequest& Request) const
{
	FCustomNavRaycastSubmission Submission;
	Submission.Request = Request;
	Env.TestRefused(What, Env.GetRuntime().SubmitRaycast(Submission), ECustomNavSubmitStatus::InvalidInput);
}

void FCustomNavSpatialInputChecks::TestRefused(const FString& What, const FCustomNavReachabilityRequest& Request) const
{
	FCustomNavReachabilitySubmission Submission;
	Submission.Request = Request;
	Env.TestRefused(What, Env.GetRuntime().SubmitReachability(Submission), ECustomNavSubmitStatus::InvalidInput);
}

FCustomNavReachabilityRequest FCustomNavSpatialInputChecks::WithAreaCost(const uint8 Area, const float Cost) const
{
	FCustomNavReachabilityRequest Request = Queries.Reachability;
	FCustomNavAreaCost& AreaCost = Request.AreaCosts.AddDefaulted_GetRef();
	AreaCost.Area = Area;
	AreaCost.Cost = Cost;
	return Request;
}

#endif
