// Created by Stalker7274

#include "Data/Struct/CustomNavigationTileAdmission.h"
#include "Data/Struct/CustomNavigationTileDecision.h"
#include "Data/Struct/CustomNavigationTileLoadRequest.h"
#include "Data/Struct/CustomNavigationTileResolveRequest.h"
#include "Data/Struct/CustomNavigationTileResolveResult.h"
#include "Data/Struct/CustomNavigationTileUnloadRequest.h"
#include "Data/Struct/CustomNavigationTileUpdateRequest.h"
#include "Runtime/CustomNavigationBuildRequestValidator.h"
#include "Runtime/CustomNavigationRuntimeState.h"
#include "Runtime/CustomNavigationTileLifecycle.h"
#include "Misc/ScopeLock.h"

FCustomNavSubmitResult FCustomNavRuntimeState::SubmitTileLoad(const FCustomNavTileLoadRequest& Request)
{
	FCustomNavTileAdmission Admission;
	Admission.Kind = ECustomNavTileRequestKind::Load;
	Admission.Key = Request.Key;
	Admission.Source = Request.Source;
	Admission.InputRevision = Request.InputRevision;
	Admission.Geometry = &Request.Geometry;
	return SubmitTile(Admission);
}

FCustomNavSubmitResult FCustomNavRuntimeState::SubmitTileUpdate(const FCustomNavTileUpdateRequest& Request)
{
	FCustomNavTileAdmission Admission;
	Admission.Kind = ECustomNavTileRequestKind::Update;
	Admission.Key = Request.Key;
	Admission.ExpectedGeneration = Request.ExpectedGeneration;
	Admission.Source = Request.Source;
	Admission.InputRevision = Request.InputRevision;
	Admission.Geometry = &Request.Geometry;
	return SubmitTile(Admission);
}

FCustomNavSubmitResult FCustomNavRuntimeState::SubmitTileUnload(const FCustomNavTileUnloadRequest& Request)
{
	FCustomNavTileAdmission Admission;
	Admission.Kind = ECustomNavTileRequestKind::Unload;
	Admission.Key = Request.Key;
	Admission.ExpectedGeneration = Request.ExpectedGeneration;
	return SubmitTile(Admission);
}

FCustomNavTileResolveResult FCustomNavRuntimeState::ResolveTile(const FCustomNavTileResolveRequest& Request) const
{
	FCustomNavTileResolveResult Result;
	Result.Key.Region = Request.Region;
	Result.Key.CoordinateFrame = Request.CoordinateFrame;
	if (Request.Point.ContainsNaN())
	{
		Result.Status = ECustomNavTileResolveStatus::InvalidPoint;
		return Result;
	}
	const FScopeLock ScopeLock(&Lock);
	const FCustomNavRuntimeRegion* const Region = Regions.Find(Request.Region);
	if (Region == nullptr || Region->CoordinateFrame != Request.CoordinateFrame
		|| (Request.ExpectedGridRevision.IsSet() && Region->GridRevision != Request.ExpectedGridRevision.GetValue()))
	{
		Result.Status = ECustomNavTileResolveStatus::UnknownRegion;
		return Result;
	}
	Result.Key.Coord = Region->Grid.FindTileAt(Request.Point);
	Result.Key.GridRevision = Region->GridRevision;
	Result.Status = Region->Grid.Contains(Result.Key.Coord) ? ECustomNavTileResolveStatus::Resolved
															: ECustomNavTileResolveStatus::OutsideGrid;
	return Result;
}

FCustomNavSubmitResult FCustomNavRuntimeState::SubmitTile(const FCustomNavTileAdmission& Request)
{
	FCustomNavSubmitResult Result;
	if (IsClosed())
	{
		Result.Status = ECustomNavSubmitStatus::ShutDown;
		return Result;
	}
	Result.Status = ECustomNavSubmitStatus::InvalidInput;
	if (!FCustomNavBuildRequestValidator::ValidateTile(Request, Result.Diagnostics))
	{
		return Result;
	}
	// Declared before the lock, so input the request did not take is freed after it.
	FCustomNavTileDecision Decision;
	bool bIsPrepared = false;
	for (;;)
	{
		{
			FCustomNavReleasedData Released;
			const FScopeLock ScopeLock(&Lock);
			Result.Status = DecideTile(Request, Decision, Result.Diagnostics);
			if (!Result.IsAccepted())
			{
				return Result;
			}
			const bool bIsGeometryNeeded = FCustomNavTileLifecycle::NeedsGeometry(Request, Decision);
			if (bIsGeometryNeeded && bIsPrepared && !Decision.Geometry.IsValid())
			{
				Result.Status = ECustomNavSubmitStatus::QueueFull;
				return Result;
			}
			if (!bIsGeometryNeeded || bIsPrepared)
			{
				AcceptTile(Request, Decision, Result, Released);
				return Result;
			}
		}
		if (!PrepareTileGeometry(Request, Decision, Result.Diagnostics))
		{
			Result.Status = ECustomNavSubmitStatus::InvalidInput;
			return Result;
		}
		bIsPrepared = true;
	}
}

bool FCustomNavRuntimeState::PrepareTileGeometry(const FCustomNavTileAdmission& Request,
	FCustomNavTileDecision& OutDecision, FCustomNavDiagnostics& Diagnostics) const
{
	check(Request.Geometry != nullptr);
	const FByteCount GeometryBytes = FCustomNavGeometryLease::ComputeBytes(*Request.Geometry);
	if (!CanEverHold(GeometryBytes, Diagnostics))
	{
		return false;
	}
	OutDecision.Geometry = PrepareGeometry(*Request.Geometry, GeometryBytes);
	return true;
}

FCustomNavRuntimeRegion* FCustomNavRuntimeState::FindTileRegion(const FCustomNavTileKey& Key)
{
	FCustomNavRuntimeRegion* const Region = Regions.Find(Key.Region);
	return Region != nullptr && Region->CoordinateFrame == Key.CoordinateFrame
				&& Region->GridRevision == Key.GridRevision
			 ? Region
			 : nullptr;
}

ECustomNavSubmitStatus FCustomNavRuntimeState::DecideTile(
	const FCustomNavTileAdmission& Request, FCustomNavTileDecision& OutDecision, FCustomNavDiagnostics& Diagnostics)
{
	if (IsClosed())
	{
		return ECustomNavSubmitStatus::ShutDown;
	}
	const FCustomNavRuntimeRegion* const Region = FindTileRegion(Request.Key);
	if (Region == nullptr || (OutDecision.GridRevision != 0 && OutDecision.GridRevision != Region->GridRevision))
	{
		return ECustomNavSubmitStatus::UnknownRegion;
	}
	OutDecision.GridRevision = Region->GridRevision;
	const ECustomNavSubmitStatus Status = FCustomNavTileLifecycle::Decide(Request, *Region, OutDecision, Diagnostics);
	if (Status != ECustomNavSubmitStatus::Accepted)
	{
		return Status;
	}
	if (Builds.IsFull() || (Request.Kind != ECustomNavTileRequestKind::Unload && !RetainedMeshes.HasRoom()))
	{
		return ECustomNavSubmitStatus::QueueFull;
	}
	return ECustomNavSubmitStatus::Accepted;
}

void FCustomNavRuntimeState::AcceptTile(const FCustomNavTileAdmission& Request, FCustomNavTileDecision& InOutDecision,
	FCustomNavSubmitResult& OutResult, FCustomNavReleasedData& Released)
{
	FCustomNavRuntimeRegion* const Region = FindTileRegion(Request.Key);
	check(Region != nullptr);
	const FIntPoint& Coord = Request.Key.Coord;
	if (InOutDecision.Transition == ECustomNavTileTransition::Complete)
	{
		OutResult.Handle.Id = AddTileRecord(*Region, Request, InOutDecision);
		// A no-op unload during a build is carried by no publication yet.
		const FRevision Published = Region->IsSettled() ? Region->Revision : UnpublishedRevision;
		FinishTile(*Region, OutResult.Handle.Id, InOutDecision.CompleteStatus, FCustomNavDiagnostics(), Published);
	}
	else
	{
		if (InOutDecision.Transition == ECustomNavTileTransition::Change)
		{
			ChangeTile(*Region, Request, InOutDecision, Released);
		}
		else if (InOutDecision.Transition == ECustomNavTileTransition::Retry)
		{
			RestartTileBuild(*Region, Released);
		}
		OutResult.Handle.Id = AddTileRecord(*Region, Request, InOutDecision);
		Region->TileSlots.FindChecked(Coord).Waiting.Add(OutResult.Handle.Id);
	}
	OutResult.Revision = Region->Revision;
	OutResult.Generation = InOutDecision.Generation;
}

FCustomNavRuntimeState::FRequestId FCustomNavRuntimeState::AddTileRecord(const FCustomNavRuntimeRegion& Region,
	const FCustomNavTileAdmission& Request, const FCustomNavTileDecision& Decision)
{
	const FRequestId Id = MakeRequestId();
	FCustomNavBuildRecord Record;
	Record.Key = Region.Request.Key;
	Record.RegionInstanceId = Region.InstanceId;
	Record.Revision = Region.Revision;
	Record.Tile = Request.Key;
	Record.Generation = Decision.Generation;
	Record.bIsTile = true;
	Builds.Add(Id, Record);
	return Id;
}
