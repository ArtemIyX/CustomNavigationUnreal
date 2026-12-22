// Created by Stalker7274

#include "Runtime/CustomNavigationTileLifecycle.h"
#include "Data/Struct/CustomNavigationDiagnostics.h"
#include "Data/Struct/CustomNavigationRuntimeRegion.h"
#include "Data/Struct/CustomNavigationTileAdmission.h"
#include "Data/Struct/CustomNavigationTileDecision.h"
#include "Data/Struct/CustomNavigationTileSlot.h"
#include "Runtime/CustomNavigationBuildRequestValidator.h"

const FCustomNavTileSlot FCustomNavTileLifecycle::UnloadedSlot;

ECustomNavSubmitStatus FCustomNavTileLifecycle::Decide(const FCustomNavTileAdmission& Request,
	const FCustomNavRuntimeRegion& Region, FCustomNavTileDecision& OutDecision, FCustomNavDiagnostics& Diagnostics)
{
	if (!IsAddressable(Request.Key, Region, Diagnostics))
	{
		return ECustomNavSubmitStatus::InvalidInput;
	}
	const FCustomNavTileSlot* const Found = Region.TileSlots.Find(Request.Key.Coord);
	const FCustomNavTileSlot& Slot = Found != nullptr ? *Found : UnloadedSlot;
	const ECustomNavSubmitStatus Status = DecideKind(Request, Slot, OutDecision, Diagnostics);
	if (Status == ECustomNavSubmitStatus::Accepted && OutDecision.Transition == ECustomNavTileTransition::Join
		&& Slot.Waiting.IsEmpty())
	{
		DecideDuplicate(Region, OutDecision);
	}
	return Status;
}

bool FCustomNavTileLifecycle::NeedsGeometry(
	const FCustomNavTileAdmission& Request, const FCustomNavTileDecision& Decision)
{
	return Decision.Transition == ECustomNavTileTransition::Change && Request.Kind != ECustomNavTileRequestKind::Unload
		&& Request.Source == ECustomNavTileInputSource::Request;
}

bool FCustomNavTileLifecycle::IsSameInput(const FCustomNavTileAdmission& Request, const FCustomNavTileTarget& Target)
{
	if (Request.Source != Target.Source)
	{
		return false;
	}
	return Request.Source == ECustomNavTileInputSource::Registry || Request.InputRevision == Target.InputRevision;
}

bool FCustomNavTileLifecycle::IsAddressable(
	const FCustomNavTileKey& Key, const FCustomNavRuntimeRegion& Region, FCustomNavDiagnostics& Diagnostics)
{
	if (Region.Mode != ECustomNavRegionMode::Streaming)
	{
		Diagnostics.Error(ECustomNavDiagnosticCode::InvalidTileRequest, FCustomNavBuildRequestValidator::StageName,
			FString::Printf(TEXT("Region %s is not streaming"), *Region.Request.Key.ToString()));
		return false;
	}
	const FIntPoint& Coord = Key.Coord;
	if (!Region.Grid.Contains(Coord))
	{
		Diagnostics.Error(ECustomNavDiagnosticCode::InvalidTileRequest, FCustomNavBuildRequestValidator::StageName,
			FString::Printf(TEXT("Tile (%d, %d) is outside the %d x %d grid"), Coord.X, Coord.Y,
				Region.Grid.NumTilesX(), Region.Grid.NumTilesY()));
		return false;
	}
	return true;
}

ECustomNavSubmitStatus FCustomNavTileLifecycle::DecideKind(const FCustomNavTileAdmission& Request,
	const FCustomNavTileSlot& Slot, FCustomNavTileDecision& OutDecision, FCustomNavDiagnostics& Diagnostics)
{
	switch (Request.Kind)
	{
		case ECustomNavTileRequestKind::Load:
			return DecideLoad(Request, Slot.Target, OutDecision, Diagnostics);
		case ECustomNavTileRequestKind::Update:
			return DecideUpdate(Request, Slot.Target, OutDecision);
		case ECustomNavTileRequestKind::Unload:
			return DecideUnload(Request, Slot, OutDecision);
	}
	checkNoEntry();
	return ECustomNavSubmitStatus::InvalidInput;
}

ECustomNavSubmitStatus FCustomNavTileLifecycle::DecideLoad(const FCustomNavTileAdmission& Request,
	const FCustomNavTileTarget& Target, FCustomNavTileDecision& OutDecision, FCustomNavDiagnostics& Diagnostics)
{
	if (!Target.IsLoaded())
	{
		OutDecision.Transition = ECustomNavTileTransition::Change;
		// The load gets its generation when it is accepted.
		OutDecision.Generation = FCustomNavTileTarget::UnloadedGeneration;
		return ECustomNavSubmitStatus::Accepted;
	}
	if (!IsSameInput(Request, Target))
	{
		const FIntPoint& Coord = Request.Key.Coord;
		Diagnostics.Error(ECustomNavDiagnosticCode::InvalidTileRequest, FCustomNavBuildRequestValidator::StageName,
			FString::Printf(
				TEXT("Tile (%d, %d) is loaded with input revision %llu of %s; update it to change its input"), Coord.X,
				Coord.Y, Target.InputRevision,
				Target.IsReadingRegistry() ? TEXT("declared geometry") : TEXT("its own geometry")));
		return ECustomNavSubmitStatus::InvalidInput;
	}
	OutDecision.Transition = ECustomNavTileTransition::Join;
	OutDecision.Generation = Target.Generation;
	return ECustomNavSubmitStatus::Accepted;
}

ECustomNavSubmitStatus FCustomNavTileLifecycle::DecideUpdate(
	const FCustomNavTileAdmission& Request, const FCustomNavTileTarget& Target, FCustomNavTileDecision& OutDecision)
{
	if (!Target.IsLoaded())
	{
		return ECustomNavSubmitStatus::UnknownTile;
	}
	if (Target.Generation != Request.ExpectedGeneration)
	{
		return ECustomNavSubmitStatus::StaleRevision;
	}
	OutDecision.Transition =
		IsSameInput(Request, Target) ? ECustomNavTileTransition::Join : ECustomNavTileTransition::Change;
	OutDecision.Generation = Target.Generation;
	return ECustomNavSubmitStatus::Accepted;
}

ECustomNavSubmitStatus FCustomNavTileLifecycle::DecideUnload(
	const FCustomNavTileAdmission& Request, const FCustomNavTileSlot& Slot, FCustomNavTileDecision& OutDecision)
{
	const FCustomNavTileTarget& Target = Slot.Target;
	if (!Target.IsLoaded())
	{
		if (!Slot.Waiting.IsEmpty() && Slot.PendingUnloadGeneration != Request.ExpectedGeneration)
		{
			return ECustomNavSubmitStatus::StaleRevision;
		}
		OutDecision.Transition =
			Slot.Waiting.IsEmpty() ? ECustomNavTileTransition::Complete : ECustomNavTileTransition::Join;
		OutDecision.Generation = Slot.Waiting.IsEmpty() ? Request.ExpectedGeneration : Slot.PendingUnloadGeneration;
		OutDecision.CompleteStatus = ECustomNavBuildStatus::Success;
		return ECustomNavSubmitStatus::Accepted;
	}
	if (Target.Generation != Request.ExpectedGeneration)
	{
		return ECustomNavSubmitStatus::StaleRevision;
	}
	OutDecision.Transition = ECustomNavTileTransition::Change;
	OutDecision.Generation = Target.Generation;
	return ECustomNavSubmitStatus::Accepted;
}

void FCustomNavTileLifecycle::DecideDuplicate(
	const FCustomNavRuntimeRegion& Region, FCustomNavTileDecision& InOutDecision)
{
	if (Region.IsSettled())
	{
		InOutDecision.Transition = ECustomNavTileTransition::Complete;
		InOutDecision.CompleteStatus = Region.Outcome.Status;
		return;
	}
	const bool bIsBuilding = Region.BuildId != FCustomNavRequestHandle::InvalidId;
	InOutDecision.Transition = bIsBuilding ? ECustomNavTileTransition::Join : ECustomNavTileTransition::Retry;
}
