// Created by Stalker7274

#include "Runtime/CustomNavigationRuntimeState.h"
#include "Data/Struct/CustomNavigationResidencyCapture.h"
#include "Data/Struct/CustomNavigationResidencyChange.h"
#include "Data/Struct/CustomNavigationTileResidencyRequest.h"
#include "Runtime/CustomNavigationBuildRequestValidator.h"
#include "Runtime/CustomNavigationResidencyPlanner.h"
#include "Runtime/CustomNavigationRuntimeProbe.h"
#include "Misc/ScopeLock.h"

FCustomNavSubmitResult FCustomNavRuntimeState::SubmitTileResidency(const FCustomNavTileResidencyRequest& Request)
{
	FCustomNavSubmitResult Result;
	FCustomNavResidencyCapture Capture;
	if (!AdmitResidency(Request, Capture, Result))
	{
		return Result;
	}
#if WITH_DEV_AUTOMATION_TESTS
	if (ProbeForTesting.IsValid())
	{
		ProbeForTesting->OnResidencyCaptured();
	}
#endif
	TArray<FCustomNavGeometryLeasePtr> Leases;
	if (!PrepareTileGeometry(Request, Leases))
	{
		Result.Status = ECustomNavSubmitStatus::QueueFull;
		return Result;
	}
	// Residency changes are deltas that compose, so one planned against an older state is planned again.
	for (;;)
	{
		FCustomNavResidencyChange Change;
		const FCustomNavResidencyPlanner Planner(Capture.Grid, Capture.Residency, Request);
		Planner.Plan(Leases, Change);
		if (TryApplyResidency(Request, Change, Capture, Result))
		{
			return Result;
		}
	}
}

bool FCustomNavRuntimeState::AdmitResidency(const FCustomNavTileResidencyRequest& Request,
	FCustomNavResidencyCapture& OutCapture, FCustomNavSubmitResult& Result)
{
	if (IsClosed())
	{
		Result.Status = ECustomNavSubmitStatus::ShutDown;
		return false;
	}
	Result.Status = ECustomNavSubmitStatus::InvalidInput;
	if (!FCustomNavBuildRequestValidator::ValidateResidency(Request, Result.Diagnostics)
		|| !CanEverHold(ComputeTileGeometryBytes(Request), Result.Diagnostics))
	{
		return false;
	}
	Result.Status = CaptureResidency(Request, OutCapture);
	if (Result.Status == ECustomNavSubmitStatus::InvalidInput)
	{
		Result.Diagnostics.Error(ECustomNavDiagnosticCode::InvalidSubmission,
			FCustomNavBuildRequestValidator::StageName,
			TEXT("The region builds every tile: change its geometry with SubmitUpdate"));
	}
	if (!Result.IsAccepted())
	{
		return false;
	}
	if (!FCustomNavBuildRequestValidator::ValidateTileCoords(Request, OutCapture.Grid, Result.Diagnostics))
	{
		Result.Status = ECustomNavSubmitStatus::InvalidInput;
		return false;
	}
	return true;
}

ECustomNavSubmitStatus FCustomNavRuntimeState::CaptureResidency(
	const FCustomNavTileResidencyRequest& Request, FCustomNavResidencyCapture& OutCapture)
{
	const FScopeLock ScopeLock(&Lock);
	if (IsClosed())
	{
		return ECustomNavSubmitStatus::ShutDown;
	}
	const FCustomNavRuntimeRegion* const Region = FindResidencyRegion(Request);
	if (Region == nullptr)
	{
		return ECustomNavSubmitStatus::UnknownRegion;
	}
	if (Region->Residency.Mode != ECustomNavTileResidency::CallerDriven)
	{
		return ECustomNavSubmitStatus::InvalidInput;
	}
	if (Request.ExpectedRevision.IsSet() && Request.ExpectedRevision.GetValue() != Region->Revision)
	{
		return ECustomNavSubmitStatus::StaleRevision;
	}
	OutCapture.Grid = Region->Grid;
	OutCapture.GridRevision = Region->GridRevision;
	OutCapture.Residency = Region->Residency;
	return ECustomNavSubmitStatus::Accepted;
}

bool FCustomNavRuntimeState::PrepareTileGeometry(
	const FCustomNavTileResidencyRequest& Request, TArray<FCustomNavGeometryLeasePtr>& OutLeases) const
{
	OutLeases.Reserve(Request.SetGeometry.Num());
	for (const FCustomNavTileGeometry& Tile : Request.SetGeometry)
	{
		FCustomNavGeometryLeasePtr Lease =
			PrepareGeometry(Tile.Geometry, FCustomNavGeometryLease::ComputeBytes(Tile.Geometry));
		if (!Lease.IsValid())
		{
			OutLeases.Empty();
			return false;
		}
		OutLeases.Add(MoveTemp(Lease));
	}
	return true;
}

FCustomNavRuntimeState::FByteCount FCustomNavRuntimeState::ComputeTileGeometryBytes(
	const FCustomNavTileResidencyRequest& Request)
{
	FByteCount Bytes = 0;
	for (const FCustomNavTileGeometry& Tile : Request.SetGeometry)
	{
		Bytes += FCustomNavGeometryLease::ComputeBytes(Tile.Geometry);
	}
	return Bytes;
}

bool FCustomNavRuntimeState::TryApplyResidency(const FCustomNavTileResidencyRequest& Request,
	FCustomNavResidencyChange& Change, FCustomNavResidencyCapture& InOutCapture, FCustomNavSubmitResult& Result)
{
	// Both may hold the last reference to replaced maps and geometry, so they are dropped after the lock.
	FCustomNavReleasedData Released;
	FCustomNavTileResidencyState StaleCapture;
	const FScopeLock ScopeLock(&Lock);
	if (IsClosed())
	{
		Result.Status = ECustomNavSubmitStatus::ShutDown;
		return true;
	}
	FCustomNavRuntimeRegion* const Region = FindResidencyRegion(Request);
	if (Region == nullptr || Region->GridRevision != InOutCapture.GridRevision)
	{
		Result.Status = ECustomNavSubmitStatus::UnknownRegion;
		return true;
	}
	if (Request.ExpectedRevision.IsSet() && Request.ExpectedRevision.GetValue() != Region->Revision)
	{
		Result.Status = ECustomNavSubmitStatus::StaleRevision;
		return true;
	}
	if (Region->Residency.Stamp != InOutCapture.Residency.Stamp)
	{
		StaleCapture = MoveTemp(InOutCapture.Residency);
		InOutCapture.Residency = Region->Residency;
		return false;
	}
	if (Change.HasMissingInput())
	{
		Result.Status = ECustomNavSubmitStatus::MissingInput;
		Result.Diagnostics.Append(Change.MissingInputs);
		return true;
	}
	Result.Status = CheckResidencyAdmission(Change);
	if (Result.IsAccepted())
	{
		Result.Handle.Id = ApplyResidency(*Region, Change, Released);
		Result.Revision = Region->Revision;
	}
	return true;
}

FCustomNavRuntimeRegion* FCustomNavRuntimeState::FindResidencyRegion(const FCustomNavTileResidencyRequest& Request)
{
	FCustomNavRuntimeRegion* const Region = Regions.Find(Request.Key);
	return Region != nullptr && Region->CoordinateFrame == Request.CoordinateFrame ? Region : nullptr;
}

ECustomNavSubmitStatus FCustomNavRuntimeState::CheckResidencyAdmission(const FCustomNavResidencyChange& Change)
{
	if (Change.IsRelease())
	{
		return ECustomNavSubmitStatus::Accepted;
	}
	const int32 NumAfter = NumResidentTiles - Change.UnloadedTiles.Num() + Change.LoadedTiles.Num();
	const bool bIsTileLimitReached = !Change.LoadedTiles.IsEmpty() && NumAfter > MaxResidentTiles;
	if (Builds.IsFull() || bIsTileLimitReached || !RetainedMeshes.HasRoom())
	{
		return ECustomNavSubmitStatus::QueueFull;
	}
	return ECustomNavSubmitStatus::Accepted;
}

FCustomNavRuntimeState::FRequestId FCustomNavRuntimeState::ApplyResidency(
	FCustomNavRuntimeRegion& Region, FCustomNavResidencyChange& Change, FCustomNavReleasedData& Released)
{
	if (!Change.ChangesInput() && !Change.ChangesTiles())
	{
		return Region.IsSettled() ? CompleteUnchanged(Region) : ReplaceBuild(Region, ++LastRevision, Released);
	}
	const FRevision Revision = ++LastRevision;
	for (const FIntPoint& Coord : Change.LoadedTiles)
	{
		Change.ResidentTiles->FindChecked(Coord) = Revision;
	}
	for (const FIntPoint& Coord : Change.SetCoords)
	{
		Change.Inputs->FindChecked(Coord).Revision = Revision;
	}
	NumResidentTiles += Change.LoadedTiles.Num() - Change.UnloadedTiles.Num();
	Released.ResidentTiles.Add(MoveTemp(Region.Residency.ResidentTiles));
	Released.Inputs.Add(MoveTemp(Region.Residency.Inputs));
	Region.Residency.ResidentTiles = MoveTemp(Change.ResidentTiles);
	Region.Residency.Inputs = MoveTemp(Change.Inputs);
	++Region.Residency.Stamp;
	// New input that no resident tile reads leaves the published tiles as they are.
	if (!Change.ChangesTiles() && Region.IsSettled())
	{
		return CompleteUnchanged(Region);
	}
	return StartResidencyBuild(Region, Change, Revision, Released);
}

FCustomNavRuntimeState::FRequestId FCustomNavRuntimeState::StartResidencyBuild(FCustomNavRuntimeRegion& Region,
	const FCustomNavResidencyChange& Change, const FRevision Revision, FCustomNavReleasedData& Released)
{
	FCustomNavPendingInput& Pending = Region.Pending;
	for (const FIntPoint& Coord : Change.UnloadedTiles)
	{
		Pending.LoadedTiles.Remove(Coord);
		Pending.UnloadedTiles.Add(Coord);
	}
	for (const FIntPoint& Coord : Change.LoadedTiles)
	{
		Pending.LoadedTiles.Add(Coord, Revision);
	}
	Pending.DirtyTiles.Append(Change.DirtyTiles);
	const FIntPoint& Running = Region.RunningBake.Coord;
	const bool bIsRunningChanged = Change.DirtyTiles.Contains(Running) || Change.LoadedTiles.Contains(Running)
								|| Change.UnloadedTiles.Contains(Running);
	// A running bake of a tile the change does not touch stays useful for the new build.
	if (bIsRunningChanged)
	{
		CancelBake(Region);
	}
	return ReplaceBuild(Region, Revision, Released);
}

void FCustomNavRuntimeState::ResetResidency(FCustomNavRuntimeRegion& Region, FCustomNavReleasedData& Released)
{
	NumResidentTiles -= Region.Residency.NumResidentTiles();
	Released.ResidentTiles.Add(MoveTemp(Region.Residency.ResidentTiles));
	Released.Inputs.Add(MoveTemp(Region.Residency.Inputs));
	++Region.Residency.Stamp;
}
