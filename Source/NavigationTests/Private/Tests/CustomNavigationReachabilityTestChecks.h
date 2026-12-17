// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationReachabilityResult.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

/** Checks and counts of reachability results shared by the reachability tests. */
class FCustomNavReachabilityTestChecks
{
public:
	using FAreaId = uint8;

	/** Costs of the same polygon in two searches match within this. */
	static constexpr float CostTolerance = 0.01f;

	explicit FCustomNavReachabilityTestChecks(FAutomationTestBase& InTest);

	/** Expects a search on Revision that no limit cut short. */
	void TestComplete(const FString& What, const FCustomNavReachabilityResult& Result, uint64 Revision) const;
	/** Expects a search on Revision that Expected cut short. */
	void TestTruncated(const FString& What, const FCustomNavReachabilityResult& Result,
		ECustomNavReachabilityTruncation Expected, uint64 Revision) const;
	/**
	 * Expects Result to be the cheapest polygons of Full, in the same order with the same costs, and fewer of them: a cut
	 * search returns what the whole search finds first, with final costs.
	 */
	void TestPrefixOf(const FString& What, const FCustomNavReachabilityResult& Result,
		const FCustomNavReachabilityResult& Full) const;
	/** Expects every walkable polygon beyond MinX in Plain to cost at least MinExtraCost more in Weighted. */
	void TestDearerBeyond(const FString& What, const FCustomNavReachabilityResult& Plain,
		const FCustomNavReachabilityResult& Weighted, double MinX, double MinExtraCost) const;

	[[nodiscard]] static bool HasPolygonOver(
		const FCustomNavReachabilityResult& Result, const FVector& Center, const FIntPoint& Coord);
	[[nodiscard]] static int32 CountAbove(const FCustomNavReachabilityResult& Result, double MinZ);
	[[nodiscard]] static int32 CountArea(const FCustomNavReachabilityResult& Result, FAreaId Area);
	/** Walkable polygons entered beyond MinX. */
	[[nodiscard]] static int32 CountBeyond(const FCustomNavReachabilityResult& Result, double MinX);

private:
	[[nodiscard]] static bool IsBeyond(const FCustomNavReachablePolygon& Polygon, double MinX);
	[[nodiscard]] static const FCustomNavReachablePolygon* FindPolygon(
		const FCustomNavReachabilityResult& Result, const FCustomNavPolygonRef& Polygon);

	FAutomationTestBase& Test;
};

#endif
