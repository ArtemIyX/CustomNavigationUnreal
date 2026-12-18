// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationProjectionRequest.h"
#include "Data/Struct/CustomNavigationRaycastRequest.h"
#include "Data/Struct/CustomNavigationReachabilityRequest.h"

#if WITH_DEV_AUTOMATION_TESTS

class FCustomNavRuntimeTestEnv;
struct FCustomNavSpatialTestQueries;

/** Submits malformed spatial requests and expects each to be refused as InvalidInput. */
class FCustomNavSpatialInputChecks
{
public:
	FCustomNavSpatialInputChecks(const FCustomNavRuntimeTestEnv& InEnv, const FCustomNavSpatialTestQueries& InQueries);

	void TestProjections() const;
	void TestRaycasts() const;
	void TestReachability() const;
	void TestAreaCosts() const;

private:
	void TestRefused(const FString& What, const FCustomNavProjectionRequest& Request) const;
	void TestRefused(const FString& What, const FCustomNavRaycastRequest& Request) const;
	void TestRefused(const FString& What, const FCustomNavReachabilityRequest& Request) const;
	[[nodiscard]] FCustomNavReachabilityRequest WithAreaCost(uint8 Area, float Cost) const;

	const FCustomNavRuntimeTestEnv& Env;
	const FCustomNavSpatialTestQueries& Queries;
};

#endif
