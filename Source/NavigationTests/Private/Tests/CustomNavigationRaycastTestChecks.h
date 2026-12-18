// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Struct/CustomNavigationRaycastRequest.h"
#include "Data/Struct/CustomNavigationRaycastResult.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

/** Checks of raycast results shared by the raycast tests. */
class FCustomNavRaycastTestChecks
{
public:
	/** A normal of a boundary that faces the start has at least this much of its length against the ray. */
	static constexpr double MinNormalFacing = 0.9;
	/** Fraction and location describe the same point within this share of the ray. */
	static constexpr double FractionTolerance = 0.01;
	/** A clear trace ends below its target within this distance [cm]. */
	static constexpr double LocationTolerance = 1.0;

	explicit FCustomNavRaycastTestChecks(FAutomationTestBase& InTest);

	void TestClear(const FString& What, const FCustomNavRaycastResult& Result, const FCustomNavRaycastRequest& Request,
		uint64 Revision) const;
	/** Expects a boundary across the ray at BoundaryX, with a normal that points back toward the start. */
	void TestBlockedAtX(const FString& What, const FCustomNavRaycastResult& Result,
		const FCustomNavRaycastRequest& Request, uint64 Revision, double BoundaryX) const;
	/** Expects a query that ended with Expected on Revision and reports no hit. */
	void TestFailed(const FString& What, const FCustomNavRaycastResult& Result, ECustomNavQueryStatus Expected,
		uint64 Revision) const;
	/** Expects a trace on Revision that ran: blocked or not, from the start polygon it was given. */
	void TestFromPolygon(
		const FString& What, const FCustomNavRaycastResult& Result, const FCustomNavPolygonRef& StartPolygon) const;

private:
	void TestSucceeded(const FString& What, const FCustomNavRaycastResult& Result, uint64 Revision) const;

	FAutomationTestBase& Test;
};

#endif
