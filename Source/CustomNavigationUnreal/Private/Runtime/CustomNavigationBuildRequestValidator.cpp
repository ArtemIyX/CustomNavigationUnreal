// Created by Stalker7274

#include "Runtime/CustomNavigationBuildRequestValidator.h"
#include "Build/CustomNavigationSnapshot.h"
#include "Data/Struct/CustomNavigationRegionBuildRequest.h"
#include "Data/Struct/CustomNavigationRegionUpdateRequest.h"
#include "Data/Struct/CustomNavigationTileAdmission.h"

const FName FCustomNavBuildRequestValidator::StageName(TEXT("Submit"));

bool FCustomNavBuildRequestValidator::ValidateRegion(
	const FCustomNavRegionBuildRequest& Request, FCustomNavTileGrid& OutGrid, FCustomNavDiagnostics& Diagnostics)
{
	if (Request.Region.Key.RegionId.IsNone())
	{
		Diagnostics.Error(ECustomNavDiagnosticCode::InvalidSubmission, StageName, TEXT("The region has no id"));
		return false;
	}
	if (Request.Residency == ECustomNavTileResidency::CallerDriven && Request.Mode == ECustomNavRegionMode::Streaming)
	{
		Diagnostics.Error(ECustomNavDiagnosticCode::InvalidSubmission, StageName,
			TEXT("Choose either caller-driven residency or streaming tile requests for a region"));
		return false;
	}
	if ((Request.Residency == ECustomNavTileResidency::CallerDriven || Request.Mode == ECustomNavRegionMode::Streaming)
		&& !Request.Geometry.IsEmpty())
	{
		Diagnostics.Error(ECustomNavDiagnosticCode::InvalidSubmission, StageName,
			TEXT("A caller-driven or streaming region takes its geometry per tile, so Geometry must be empty"));
		return false;
	}
	if (!ValidateGeometry(Request.Geometry, Diagnostics))
	{
		return false;
	}
	if (!CustomNavigation::ValidateSettings(Request.Region.Settings, Diagnostics))
	{
		return false;
	}
	OutGrid = FCustomNavTileGrid::Make(Request.Region.WorldBounds, Request.Region.Settings, Diagnostics);
	return OutGrid.IsValid()
		&& CustomNavigation::ValidateSnapshotHeight(
			OutGrid.GetInputBounds(FIntPoint::ZeroValue), Request.Region.Settings, Diagnostics);
}

bool FCustomNavBuildRequestValidator::ValidateUpdate(
	const FCustomNavRegionUpdateRequest& Request, FCustomNavDiagnostics& Diagnostics)
{
	return ValidateGeometry(Request.Geometry, Diagnostics) && ValidateDirtyBounds(Request.DirtyBounds, Diagnostics);
}

bool FCustomNavBuildRequestValidator::ValidateTile(
	const FCustomNavTileAdmission& Request, FCustomNavDiagnostics& Diagnostics)
{
	if (!ValidateTileKey(Request.Key, Diagnostics))
	{
		return false;
	}
	if (Request.Source != ECustomNavTileInputSource::Request && Request.Source != ECustomNavTileInputSource::Registry)
	{
		Diagnostics.Error(ECustomNavDiagnosticCode::InvalidSubmission, StageName, TEXT("Unknown tile input source"));
		return false;
	}
	if (Request.Geometry == nullptr)
	{
		return true;
	}
	if (Request.Source == ECustomNavTileInputSource::Registry && !Request.Geometry->IsEmpty())
	{
		Diagnostics.Error(ECustomNavDiagnosticCode::InvalidSubmission, StageName,
			TEXT("A tile that reads declared geometry brings none of its own"));
		return false;
	}
	return ValidateGeometry(*Request.Geometry, Diagnostics);
}

bool FCustomNavBuildRequestValidator::ValidateTileKey(const FCustomNavTileKey& Key, FCustomNavDiagnostics& Diagnostics)
{
	if (Key.Region.RegionId.IsNone())
	{
		Diagnostics.Error(
			ECustomNavDiagnosticCode::InvalidSubmission, StageName, TEXT("The tile key has no region id"));
		return false;
	}
	return true;
}

bool FCustomNavBuildRequestValidator::ValidateGeometry(
	const TArray<FCustomNavGeometryChunkPtr>& Geometry, FCustomNavDiagnostics& Diagnostics)
{
	for (int32 Index = 0; Index < Geometry.Num(); ++Index)
	{
		if (!Geometry[Index].IsValid())
		{
			Diagnostics.Error(ECustomNavDiagnosticCode::InvalidSubmission, StageName,
				FString::Printf(TEXT("Geometry chunk %d is null"), Index));
			return false;
		}
	}
	return true;
}

bool FCustomNavBuildRequestValidator::ValidateDirtyBounds(
	const TArray<FBox>& DirtyBounds, FCustomNavDiagnostics& Diagnostics)
{
	if (DirtyBounds.IsEmpty())
	{
		Diagnostics.Error(
			ECustomNavDiagnosticCode::InvalidSubmission, StageName, TEXT("The update has no dirty bounds"));
		return false;
	}
	for (int32 Index = 0; Index < DirtyBounds.Num(); ++Index)
	{
		if (!IsUsableBox(DirtyBounds[Index]))
		{
			Diagnostics.Error(ECustomNavDiagnosticCode::InvalidSubmission, StageName,
				FString::Printf(TEXT("Dirty bounds %d are unset, inverted or not finite"), Index));
			return false;
		}
	}
	return true;
}

bool FCustomNavBuildRequestValidator::IsUsableBox(const FBox& Box)
{
	return Box.IsValid && !Box.ContainsNaN() && Box.Min.X <= Box.Max.X && Box.Min.Y <= Box.Max.Y
		&& Box.Min.Z <= Box.Max.Z;
}
