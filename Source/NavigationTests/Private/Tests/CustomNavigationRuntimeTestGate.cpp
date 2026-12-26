// Created by Stalker7274

#include "Tests/CustomNavigationRuntimeTestGate.h"
#include "Data/Struct/CustomNavigationCancellation.h"
#include "Runtime/CustomNavigationRuntime.h"
#include "Misc/ScopeLock.h"

THIRD_PARTY_INCLUDES_START
#include "Detour/DetourAlloc.h"
THIRD_PARTY_INCLUDES_END

#if WITH_DEV_AUTOMATION_TESTS

void FCustomNavRuntimeTestGate::HoldBake(const FCustomNavRegionKey& Key, const FIntPoint& Coord)
{
	const FScopeLock ScopeLock(&Lock);
	BakeReleased->Reset();
	BakeHeld->Reset();
	HeldKey = Key;
	HeldCoord = Coord;
}

void FCustomNavRuntimeTestGate::ReleaseBakes()
{
	const FScopeLock ScopeLock(&Lock);
	HeldKey = FCustomNavRegionKey();
	HeldCoord = FIntPoint(INDEX_NONE, INDEX_NONE);
	BakeReleased->Trigger();
}

void FCustomNavRuntimeTestGate::HoldBakeResults()
{
	const FScopeLock ScopeLock(&Lock);
	BakeResultReleased->Reset();
	BakeResultHeld->Reset();
	bIsHoldingBakeResults = true;
}

void FCustomNavRuntimeTestGate::ReleaseBakeResults()
{
	const FScopeLock ScopeLock(&Lock);
	bIsHoldingBakeResults = false;
	BakeResultReleased->Trigger();
}

bool FCustomNavRuntimeTestGate::WaitForHeldBakeResult()
{
	return BakeResultHeld->Wait(TimeoutMs);
}

void FCustomNavRuntimeTestGate::OnTileBaked()
{
	{
		const FScopeLock ScopeLock(&Lock);
		if (!bIsHoldingBakeResults)
		{
			return;
		}
		BakeResultHeld->Trigger();
	}
	BakeResultReleased->Wait();
}

void FCustomNavRuntimeTestGate::RejectNextCandidate()
{
	const FScopeLock ScopeLock(&Lock);
	bRejectNextCandidate = true;
}

bool FCustomNavRuntimeTestGate::ConsumeStaleCandidate()
{
	const FScopeLock ScopeLock(&Lock);
	const bool bReject = bRejectNextCandidate;
	bRejectNextCandidate = false;
	return bReject;
}

void FCustomNavRuntimeTestGate::HoldPublication()
{
	const FScopeLock ScopeLock(&Lock);
	PublicationReleased->Reset();
	PublicationHeld->Reset();
	bIsHoldingPublication = true;
}

void FCustomNavRuntimeTestGate::ReleasePublicationOnce()
{
	const FScopeLock ScopeLock(&Lock);
	bHoldNextPublication = true;
	PublicationHeld->Reset();
	PublicationReleased->Trigger();
}

void FCustomNavRuntimeTestGate::ReleasePublication()
{
	const FScopeLock ScopeLock(&Lock);
	bIsHoldingPublication = false;
	PublicationReleased->Trigger();
}

ICustomNavRuntimeProbe::FCandidatePtr FCustomNavRuntimeTestGate::TakeHeldCandidate()
{
	const FScopeLock ScopeLock(&Lock);
	return MoveTemp(HeldCandidate);
}

bool FCustomNavRuntimeTestGate::WaitForHeldPublication()
{
	return PublicationHeld->Wait(TimeoutMs);
}

void FCustomNavRuntimeTestGate::OnBuildReadyToPublish(const FCandidatePtr& Candidate)
{
	{
		const FScopeLock ScopeLock(&Lock);
		if (!bIsHoldingPublication)
		{
			return;
		}
		HeldCandidate = Candidate;
		PublicationHeld->Trigger();
	}
	PublicationReleased->Wait();
	const FScopeLock ScopeLock(&Lock);
	if (bHoldNextPublication)
	{
		bHoldNextPublication = false;
		PublicationReleased->Reset();
	}
}

void FCustomNavRuntimeTestGate::HoldQueries()
{
	const FScopeLock ScopeLock(&Lock);
	QueryReleased->Reset();
	QueryHeld->Reset();
	bIsHoldingQueries = true;
}

void FCustomNavRuntimeTestGate::ReleaseQueries()
{
	const FScopeLock ScopeLock(&Lock);
	bIsHoldingQueries = false;
	QueryReleased->Trigger();
}

void FCustomNavRuntimeTestGate::ReleaseAll()
{
	ReleaseBakes();
	ReleaseBakeResults();
	ReleaseQueries();
	ReleasePublication();
}

void FCustomNavRuntimeTestGate::StopRuntimeOnNextQuery(FCustomNavRuntime& Runtime)
{
	const FScopeLock ScopeLock(&Lock);
	RuntimeToStopOnQuery = &Runtime;
	QueryShutdownReturned->Reset();
}

void FCustomNavRuntimeTestGate::FailDetourAllocationOnNextQuery(const int32 NumAllocationsBeforeFailure)
{
	const FScopeLock ScopeLock(&Lock);
	AllocationsBeforeQueryFailure = NumAllocationsBeforeFailure;
}

void FCustomNavRuntimeTestGate::ReplaceRegionOnNextGridCapture(
	FCustomNavRuntime& Runtime, const FCustomNavRegionBuildRequest& Replacement)
{
	const FScopeLock ScopeLock(&Lock);
	RuntimeToReplaceOnUpdate = &Runtime;
	ReplacementRequest = Replacement;
	InterleavedUpdate.Reset();
	ReplacementHandle = FCustomNavRequestHandle();
}

void FCustomNavRuntimeTestGate::UpdateRegionOnNextGridCapture(
	FCustomNavRuntime& Runtime, const FCustomNavRegionUpdateRequest& Update)
{
	const FScopeLock ScopeLock(&Lock);
	RuntimeToReplaceOnUpdate = &Runtime;
	InterleavedUpdate = Update;
	ReplacementHandle = FCustomNavRequestHandle();
}

void FCustomNavRuntimeTestGate::ShutdownOnNextGeometryPrepared(FCustomNavRuntime& Runtime)
{
	const FScopeLock ScopeLock(&Lock);
	RuntimeToStopOnPrepared = &Runtime;
}

void FCustomNavRuntimeTestGate::ReplaceRegionOnNextGeometryPrepared(
	FCustomNavRuntime& Runtime, const FCustomNavRegionBuildRequest& Replacement)
{
	const FScopeLock ScopeLock(&Lock);
	RuntimeToReplaceOnPrepared = &Runtime;
	PreparedReplacementRequest = Replacement;
	ReplacementHandle = FCustomNavRequestHandle();
}

int32 FCustomNavRuntimeTestGate::GetNumPreparedGeometry() const
{
	const FScopeLock ScopeLock(&Lock);
	return NumPreparedGeometry;
}

void FCustomNavRuntimeTestGate::OnGeometryPrepared()
{
	FCustomNavRuntime* RuntimeToStop = nullptr;
	FCustomNavRuntime* RuntimeToReplace = nullptr;
	FCustomNavRegionBuildRequest Replacement;
	{
		const FScopeLock ScopeLock(&Lock);
		++NumPreparedGeometry;
		RuntimeToStop = RuntimeToStopOnPrepared;
		RuntimeToStopOnPrepared = nullptr;
		RuntimeToReplace = RuntimeToReplaceOnPrepared;
		RuntimeToReplaceOnPrepared = nullptr;
		if (RuntimeToReplace != nullptr)
		{
			Replacement = MoveTemp(PreparedReplacementRequest);
		}
	}
	if (RuntimeToStop != nullptr)
	{
		RuntimeToStop->Shutdown();
	}
	if (RuntimeToReplace != nullptr)
	{
		ReplacementHandle = RuntimeToReplace->SubmitRegion(Replacement).Handle;
	}
}

void FCustomNavRuntimeTestGate::OnUpdateGridCaptured()
{
	FCustomNavRuntime* Runtime = nullptr;
	FCustomNavRegionBuildRequest Request;
	TOptional<FCustomNavRegionUpdateRequest> Update;
	{
		const FScopeLock ScopeLock(&Lock);
		Runtime = RuntimeToReplaceOnUpdate;
		if (Runtime == nullptr)
		{
			return;
		}
		RuntimeToReplaceOnUpdate = nullptr;
		Request = MoveTemp(ReplacementRequest);
		Update = MoveTemp(InterleavedUpdate);
		InterleavedUpdate.Reset();
	}
	ReplacementHandle =
		Update.IsSet() ? Runtime->SubmitUpdate(Update.GetValue()).Handle : Runtime->SubmitRegion(Request).Handle;
}

void FCustomNavRuntimeTestGate::ChangeResidencyOnNextCapture(
	FCustomNavRuntime& Runtime, const FCustomNavTileResidencyRequest& Interleaved)
{
	const FScopeLock ScopeLock(&Lock);
	RuntimeToChangeOnResidency = &Runtime;
	InterleavedResidency = Interleaved;
	ReplacementHandle = FCustomNavRequestHandle();
}

void FCustomNavRuntimeTestGate::OnResidencyCaptured()
{
	FCustomNavRuntime* Runtime = nullptr;
	TOptional<FCustomNavTileResidencyRequest> Interleaved;
	{
		const FScopeLock ScopeLock(&Lock);
		Runtime = RuntimeToChangeOnResidency;
		if (Runtime == nullptr)
		{
			return;
		}
		// Cleared first, so the interleaved submission does not interleave again.
		RuntimeToChangeOnResidency = nullptr;
		Interleaved = MoveTemp(InterleavedResidency);
		InterleavedResidency.Reset();
	}
	ReplacementHandle = Runtime->SubmitTileResidency(Interleaved.GetValue()).Handle;
}

void FCustomNavRuntimeTestGate::CancelOnNextCollectionBlock(
	FCustomNavRuntime& Runtime, const FCustomNavRequestHandle& Handle)
{
	const FScopeLock ScopeLock(&Lock);
	RuntimeToCancelOnCollect = &Runtime;
	HandleToCancelOnCollect = Handle;
}

void FCustomNavRuntimeTestGate::OnCollectionBlockFinished()
{
	FCustomNavRuntime* Runtime = nullptr;
	FCustomNavRequestHandle Handle;
	{
		const FScopeLock ScopeLock(&Lock);
		Runtime = RuntimeToCancelOnCollect;
		if (Runtime == nullptr)
		{
			return;
		}
		RuntimeToCancelOnCollect = nullptr;
		Handle = HandleToCancelOnCollect;
	}
	const bool bWasCancelled = Runtime->Cancel(Handle);
	ensure(bWasCancelled);
}

bool FCustomNavRuntimeTestGate::WaitForHeldBake()
{
	return BakeHeld->Wait(TimeoutMs);
}

bool FCustomNavRuntimeTestGate::WaitForHeldQuery()
{
	return QueryHeld->Wait(TimeoutMs);
}

bool FCustomNavRuntimeTestGate::WaitForQueryShutdown()
{
	return QueryShutdownReturned->Wait(TimeoutMs);
}

TArray<FCustomNavBuildToken> FCustomNavRuntimeTestGate::GetBakes() const
{
	const FScopeLock ScopeLock(&Lock);
	return Bakes;
}

TArray<FCustomNavRequestHandle> FCustomNavRuntimeTestGate::GetQueries() const
{
	const FScopeLock ScopeLock(&Lock);
	return Queries;
}

bool FCustomNavRuntimeTestGate::HasUsedGameThread() const
{
	const FScopeLock ScopeLock(&Lock);
	return bHasUsedGameThread;
}

void FCustomNavRuntimeTestGate::OnBakeStarting(
	const FCustomNavBuildToken& Token, const FCustomNavCancellation& Cancellation)
{
	RecordThread();
	if (!RecordBake(Token))
	{
		return;
	}
	BakeHeld->Trigger();
	while (!Cancellation.IsCancelled() && !BakeReleased->Wait(CancellationPollMs))
	{
	}
}

void FCustomNavRuntimeTestGate::OnQueryStarting(const FCustomNavRequestHandle& Handle)
{
	RecordThread();
	FCustomNavRuntime* Runtime = nullptr;
	int32 NumAllocationsBeforeFailure = INDEX_NONE;
	if (RecordQuery(Handle, Runtime, NumAllocationsBeforeFailure))
	{
		QueryHeld->Trigger();
		QueryReleased->Wait();
	}
	if (Runtime != nullptr)
	{
		Runtime->Shutdown();
		QueryShutdownReturned->Trigger();
	}
	CustomNavRecast::dtFailAllocationAfterForTesting(NumAllocationsBeforeFailure);
}

bool FCustomNavRuntimeTestGate::RecordBake(const FCustomNavBuildToken& Token)
{
	const FScopeLock ScopeLock(&Lock);
	Bakes.Add(Token);
	return Token.Key == HeldKey && Token.TileCoord == HeldCoord;
}

bool FCustomNavRuntimeTestGate::RecordQuery(
	const FCustomNavRequestHandle& Handle, FCustomNavRuntime*& OutRuntimeToStop, int32& OutAllocationsBeforeFailure)
{
	const FScopeLock ScopeLock(&Lock);
	Queries.Add(Handle);
	OutRuntimeToStop = RuntimeToStopOnQuery;
	RuntimeToStopOnQuery = nullptr;
	OutAllocationsBeforeFailure = AllocationsBeforeQueryFailure;
	AllocationsBeforeQueryFailure = INDEX_NONE;
	return bIsHoldingQueries != 0;
}

void FCustomNavRuntimeTestGate::RecordThread()
{
	const FScopeLock ScopeLock(&Lock);
	bHasUsedGameThread = bHasUsedGameThread || IsInGameThread();
}

#endif
