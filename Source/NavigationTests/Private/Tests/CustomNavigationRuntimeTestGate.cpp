// Created by Stalker7274

#include "Tests/CustomNavigationRuntimeTestGate.h"
#include "Data/Struct/CustomNavigationCancellation.h"
#include "Runtime/CustomNavigationRuntime.h"
#include "Misc/ScopeLock.h"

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
	ReleaseQueries();
}

void FCustomNavRuntimeTestGate::StopRuntimeOnNextQuery(FCustomNavRuntime& Runtime)
{
	const FScopeLock ScopeLock(&Lock);
	RuntimeToStopOnQuery = &Runtime;
	QueryShutdownReturned->Reset();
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
	if (RecordQuery(Handle, Runtime))
	{
		QueryHeld->Trigger();
		QueryReleased->Wait();
	}
	if (Runtime != nullptr)
	{
		Runtime->Shutdown();
		QueryShutdownReturned->Trigger();
	}
}

bool FCustomNavRuntimeTestGate::RecordBake(const FCustomNavBuildToken& Token)
{
	const FScopeLock ScopeLock(&Lock);
	Bakes.Add(Token);
	return Token.Key == HeldKey && Token.TileCoord == HeldCoord;
}

bool FCustomNavRuntimeTestGate::RecordQuery(const FCustomNavRequestHandle& Handle, FCustomNavRuntime*& OutRuntimeToStop)
{
	const FScopeLock ScopeLock(&Lock);
	Queries.Add(Handle);
	OutRuntimeToStop = RuntimeToStopOnQuery;
	RuntimeToStopOnQuery = nullptr;
	return bIsHoldingQueries != 0;
}

void FCustomNavRuntimeTestGate::RecordThread()
{
	const FScopeLock ScopeLock(&Lock);
	bHasUsedGameThread = bHasUsedGameThread || IsInGameThread();
}

#endif
