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
	/** Why a region submission is InvalidInput; empty otherwise. */
	FCustomNavDiagnostics Diagnostics;

	[[nodiscard]] bool IsAccepted() const { return Status == ECustomNavSubmitStatus::Accepted; }
};
