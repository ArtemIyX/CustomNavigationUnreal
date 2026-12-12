// Created by Stalker7274

#include "Subsystem/CustomNavigationWorldSubsystem.h"
#include "Build/CustomNavigationTiledRegion.h"
#include "Data/Struct/CustomNavigationBuildResult.h"

namespace CustomNavigationPrivate
{
	static const FName StageScheduleName(TEXT("Schedule"));
}

void UCustomNavigationWorldSubsystem::OnBuildCompleted(FCustomNavBuildResult&& Result)
{
	check(IsInGameThread());
	const FCustomNavBuildToken& Token = Result.Token;

	if (Token.RequestId == ActiveRequestId)
	{
		ActiveRequestId = 0;
		ActiveKey = FCustomNavRegionKey();
	}

	if (bClosing || Token.WorldLifetimeId != WorldLifetimeId)
	{
		UE_LOG(LogCustomNavigation, Verbose, TEXT("Discard %s: world closing or replaced"), *Token.ToString());
		return;
	}

	FRegionRecord* Record = Regions.Find(Token.Key);
	if (!Record)
	{
		UE_LOG(LogCustomNavigation, Verbose, TEXT("Discard %s: region removed"), *Token.ToString());
		EnsureTicker();
		return;
	}
	if (Token.IsTile())
	{
		OnTileBuildCompleted(*Record, MoveTemp(Result));
		return;
	}

	const bool bIsRunningJob = Record->RunningRequestId == Token.RequestId;
	FCustomNavDiagnostics CollectDiagnostics;
	bool bWasProtected = false;
	bool bDynamicUnsupported = false;
	if (bIsRunningJob)
	{
		Record->RunningRequestId = 0;
		Record->RunningCancellation.Reset();
		CollectDiagnostics = MoveTemp(Record->RunningCollectDiagnostics);
		Record->RunningCollectDiagnostics = FCustomNavDiagnostics();
		bWasProtected = Record->bRunningProtected;
		Record->bRunningProtected = false;
		bDynamicUnsupported = Record->bRunningDynamicUnsupported;
	}

	// Built from this region record, with its current inputs, in the current world frame. Checked for every result,
	// because an input change cannot cancel a job whose result is already queued.
	const bool bSameInputs = Token.RegionInstanceId == Record->InstanceId && Token.OriginGeneration == OriginGeneration
		&& Token.InputGeneration == Record->InputGeneration;

	// Starvation guard: an obsolete but successful build of a region whose geometry has been changing for too long
	// replaces an older published mesh, flagged stale. Protection is dropped (and the job cancelled) as soon as
	// anything but provider geometry changes, so only builds that were correct for an older geometry state qualify.
	// Consumers asking for current data still get nothing until the newest revision is built; those that accept stale
	// data get progressively fresher meshes instead of none.
	const bool bObsolete = Token.DesiredRevision != Record->DesiredRevision;
	const uint64 PublishedRevisionNow = Record->Published.IsValid() ? Record->PublishedRevision : 0;
	if (bIsRunningJob && bSameInputs && bObsolete && bWasProtected && Policy.bPublishStaleUnderChurn
		&& Result.Status == ECustomNavBuildStatus::Success && Result.Mesh.IsValid() && Token.DesiredRevision > PublishedRevisionNow)
	{
		CollectDiagnostics.Append(Result.Diagnostics);
		CollectDiagnostics.Warning(ECustomNavDiagnosticCode::PublishedUnderChurn, CustomNavigationPrivate::StageScheduleName, FString::Printf(
			TEXT("Region kept changing for over %.2f s; published revision %llu as stale while revision %llu is pending"),
			Policy.MaxLatencySeconds, Token.DesiredRevision, Record->DesiredRevision));
		Record->Published = Result.Mesh;
		Record->PublishedRevision = Token.DesiredRevision;
		Record->bPublishedDynamicUnsupported = bDynamicUnsupported;
		Record->LastOutcome = Result.Status;
		Record->LastOutcomeRevision = Token.DesiredRevision;
		Record->LastDiagnostics = MoveTemp(CollectDiagnostics);
		// Everything changed after collection started is still missing from the mesh.
		Record->OldestUnpublishedChangeTime = Record->RunningDispatchTime;
		UE_LOG(LogCustomNavigation, Log, TEXT("Region %s under churn: published rev %llu as stale (desired %llu)"),
		       *Token.Key.ToString(), Token.DesiredRevision, Record->DesiredRevision);

		const FCustomNavRegionKey Key = Record->Key;
		const FCustomNavRegionStatus Status = MakeStatus(*Record);
		if (Record->bPending)
		{
			EnqueuePending(Key);
		}
		Record = nullptr; // listeners may modify the region map
		OnRegionBuildFinished.Broadcast(Key, Status);
		return;
	}

	if (!bIsRunningJob || !bSameInputs || bObsolete || Result.Status == ECustomNavBuildStatus::Cancelled)
	{
		++Record->DiscardedCompletions;
		UE_LOG(LogCustomNavigation, Verbose, TEXT("Discard %s: obsolete (desired revision is %llu)"), *Token.ToString(), Record->DesiredRevision);
		if (Record->bPending)
		{
			EnqueuePending(Record->Key);
		}
		return;
	}

	CollectDiagnostics.Append(Result.Diagnostics);
	Record->LastOutcome = Result.Status;
	Record->LastOutcomeRevision = Token.DesiredRevision;
	Record->LastDiagnostics = MoveTemp(CollectDiagnostics);
	// The desired revision has a final outcome: nothing is waiting any more.
	Record->OldestUnpublishedChangeTime.Reset();

	if (Result.Status == ECustomNavBuildStatus::Success && Result.Mesh.IsValid())
	{
		Record->Published = Result.Mesh;
		Record->PublishedRevision = Token.DesiredRevision;
		Record->bPublishedDynamicUnsupported = bDynamicUnsupported;
		UE_LOG(LogCustomNavigation, Log, TEXT("Built region %s rev %llu: %d polys, %d detail tris in %.2f ms"),
		       *Token.Key.ToString(), Token.DesiredRevision, Result.Mesh->NumPolygons(), Result.Mesh->DetailTriangles.Num() / 3, Result.TotalBuildMs);
	}
	else
	{
		const FCustomNavDiagnostic* FirstError = Record->LastDiagnostics.FirstError();
		UE_LOG(LogCustomNavigation, Warning, TEXT("Build of region %s rev %llu finished with %s%s%s"),
		       *Token.Key.ToString(), Token.DesiredRevision, *UEnum::GetValueAsString(Result.Status),
		       FirstError ? TEXT(": ") : TEXT(""), FirstError ? *FirstError->ToString() : TEXT(""));
	}

	const FCustomNavRegionKey Key = Record->Key;
	const FCustomNavRegionStatus Status = MakeStatus(*Record);
	Record = nullptr; // listeners may modify the region map

	OnRegionBuildFinished.Broadcast(Key, Status);

	if (PendingQueue.Num() > 0)
	{
		EnsureTicker();
	}
}

void UCustomNavigationWorldSubsystem::FinishWithoutWorker(FRegionRecord& Record, ECustomNavBuildStatus Status,
	FCustomNavDiagnostics&& Diagnostics, TOptional<uint64> FinishedRevision)
{
	Record.LastOutcome = Status;
	Record.LastOutcomeRevision = FinishedRevision.Get(Record.DesiredRevision);
	Record.LastDiagnostics = MoveTemp(Diagnostics);
	if (Record.LastOutcomeRevision == Record.DesiredRevision)
	{
		Record.OldestUnpublishedChangeTime.Reset();
	}

	const FCustomNavDiagnostic* FirstError = Record.LastDiagnostics.FirstError();
	UE_LOG(LogCustomNavigation, Warning, TEXT("Region %s rev %llu not built: %s%s%s"), *Record.Key.ToString(),
		Record.LastOutcomeRevision, *UEnum::GetValueAsString(Status), FirstError ? TEXT(": ") : TEXT(""),
		FirstError ? *FirstError->ToString() : TEXT(""));

	const FCustomNavRegionKey Key = Record.Key;
	const FCustomNavRegionStatus RegionStatus = MakeStatus(Record);
	OnRegionBuildFinished.Broadcast(Key, RegionStatus);
}
