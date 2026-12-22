// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Enums/CustomNavigationSubmitStatus.h"

struct FCustomNavDiagnostics;
struct FCustomNavRuntimeRegion;
struct FCustomNavTileAdmission;
struct FCustomNavTileDecision;
struct FCustomNavTileKey;
struct FCustomNavTileSlot;
struct FCustomNavTileTarget;

/**
 * The rules of tile requests: what a request does to its tile, given what the tile is asked to be and what the region is
 * doing. Changes nothing, so FCustomNavRuntimeState can decide again under the lock after it reserved the input.
 */
class FCustomNavTileLifecycle
{
public:
	/**
	 * Returns the refusal, or Accepted with OutDecision filled except for its geometry. Region must hold the key's
	 * region in the key's frame.
	 */
	[[nodiscard]] static ECustomNavSubmitStatus Decide(const FCustomNavTileAdmission& Request,
		const FCustomNavRuntimeRegion& Region, FCustomNavTileDecision& OutDecision, FCustomNavDiagnostics& Diagnostics);
	/** The request brings input that the tile is going to use, so it has to be reserved first. */
	[[nodiscard]] static bool NeedsGeometry(
		const FCustomNavTileAdmission& Request, const FCustomNavTileDecision& Decision);
	/** The region is streaming and the tile is on its grid. */
	[[nodiscard]] static bool IsAddressable(
		const FCustomNavTileKey& Key, const FCustomNavRuntimeRegion& Region, FCustomNavDiagnostics& Diagnostics);

private:
	/** A tile that is not in the slots of its region: unloaded, nothing waiting. */
	static const FCustomNavTileSlot UnloadedSlot;

	/** The request asks for the input the tile has already. */
	[[nodiscard]] static bool IsSameInput(const FCustomNavTileAdmission& Request, const FCustomNavTileTarget& Target);
	[[nodiscard]] static ECustomNavSubmitStatus DecideKind(const FCustomNavTileAdmission& Request,
		const FCustomNavTileSlot& Slot, FCustomNavTileDecision& OutDecision, FCustomNavDiagnostics& Diagnostics);
	[[nodiscard]] static ECustomNavSubmitStatus DecideLoad(const FCustomNavTileAdmission& Request,
		const FCustomNavTileTarget& Target, FCustomNavTileDecision& OutDecision, FCustomNavDiagnostics& Diagnostics);
	[[nodiscard]] static ECustomNavSubmitStatus DecideUpdate(const FCustomNavTileAdmission& Request,
		const FCustomNavTileTarget& Target, FCustomNavTileDecision& OutDecision);
	[[nodiscard]] static ECustomNavSubmitStatus DecideUnload(
		const FCustomNavTileAdmission& Request, const FCustomNavTileSlot& Slot, FCustomNavTileDecision& OutDecision);
	/** A duplicate with nothing waiting: done if the region is published, otherwise it waits for or restarts a build. */
	static void DecideDuplicate(const FCustomNavRuntimeRegion& Region, FCustomNavTileDecision& InOutDecision);
};
