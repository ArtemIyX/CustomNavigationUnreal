// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Enums/CustomNavigationSubmitStatus.h"
#include "Data/Struct/CustomNavigationDiagnostics.h"
#include "Data/Struct/CustomNavigationRequestHandle.h"

/** What FCustomNavRuntime answers to a submission, before any work runs. */
struct FCustomNavSubmitResult
{
	ECustomNavSubmitStatus Status = ECustomNavSubmitStatus::None;
	/** Valid only when the submission was accepted. */
	FCustomNavRequestHandle Handle;
	/** Why a region submission, an update or a tile request is InvalidInput; empty otherwise. */
	FCustomNavDiagnostics Diagnostics;
	/**
	 * Revision of an accepted region submission, including a no-op update, or the region revision an accepted tile request
	 * left. Zero for query submissions or refusals.
	 */
	uint64 Revision = 0;
	/** Generation of the tile an accepted tile request targets; update and unload requests name it. Zero otherwise. */
	uint64 Generation = 0;
	/** Grid identity of an accepted SubmitRegion, unique across runtimes in this process. Zero for other submissions. */
	uint64 GridRevision = 0;
	/** Input revision of the coordinate after an accepted geometry request; the next one names it. Zero otherwise. */
	uint64 InputRevision = 0;

	[[nodiscard]] bool IsAccepted() const { return Status == ECustomNavSubmitStatus::Accepted; }
};
