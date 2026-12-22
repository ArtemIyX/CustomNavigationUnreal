// Created by Stalker7274

#include "Runtime/CustomNavigationBuildRequestValidator.h"
#include "Data/Struct/CustomNavigationCancellation.h"
#include "Data/Struct/CustomNavigationDiagnostics.h"
#include "Data/Struct/CustomNavigationTileContribution.h"
#include "Data/Struct/CustomNavigationTileGeometryRequest.h"
#include "Runtime/CustomNavigationChunkBounds.h"

bool FCustomNavBuildRequestValidator::ValidateGeometryRequest(
	const FCustomNavTileGeometryRequest& Request, FCustomNavDiagnostics& Diagnostics)
{
	if (!ValidateTileKey(Request.Key, Diagnostics))
	{
		return false;
	}
	const bool bIsSet = Request.Operation == ECustomNavTileGeometryOperation::SetGeometry;
	if (!bIsSet && Request.Operation != ECustomNavTileGeometryOperation::DeclareEmpty
		&& Request.Operation != ECustomNavTileGeometryOperation::Withdraw)
	{
		Diagnostics.Error(
			ECustomNavDiagnosticCode::InvalidSubmission, StageName, TEXT("Unknown tile geometry operation"));
		return false;
	}
	if (bIsSet && Request.Geometry.IsEmpty())
	{
		Diagnostics.Error(ECustomNavDiagnosticCode::InvalidSubmission, StageName,
			TEXT("The request sets no geometry; declare the tile empty if it has none"));
		return false;
	}
	if (!bIsSet && !Request.Geometry.IsEmpty())
	{
		Diagnostics.Error(ECustomNavDiagnosticCode::InvalidSubmission, StageName,
			TEXT("Only a request that sets geometry may carry any"));
		return false;
	}
	if (!ValidateGeometry(Request.Geometry, Diagnostics))
	{
		return false;
	}
	if (!bIsSet)
	{
		return true;
	}
	for (const FCustomNavGeometryChunkPtr& Chunk : Request.Geometry)
	{
		if (!Chunk->Indices.IsEmpty() || !Chunk->SolidVolumes.IsEmpty())
		{
			return true;
		}
	}
	Diagnostics.Error(ECustomNavDiagnosticCode::InvalidSubmission, StageName,
		TEXT("No chunk of the request holds any geometry; declare the tile empty if it has none"));
	return false;
}

bool FCustomNavBuildRequestValidator::MeasureGeometry(const TArray<FCustomNavGeometryChunkPtr>& Geometry,
	FCustomNavTileContribution& OutContribution, FCustomNavDiagnostics& Diagnostics)
{
	OutContribution.Bounds = FBox(ForceInit);
	const TSharedRef<TArray<FBox>, ESPMode::ThreadSafe> AllBounds = MakeShared<TArray<FBox>, ESPMode::ThreadSafe>();
	AllBounds->Reserve(Geometry.Num());
	const FCustomNavCancellation NeverCancelled;
	for (int32 Index = 0; Index < Geometry.Num(); ++Index)
	{
		FBox ChunkBounds;
		if (!FCustomNavChunkBounds::Compute(*Geometry[Index], NeverCancelled, ChunkBounds)
			|| FCustomNavChunkBounds::IsUnbounded(ChunkBounds))
		{
			Diagnostics.Error(ECustomNavDiagnosticCode::InvalidSubmission, StageName,
				FString::Printf(TEXT("The extent of geometry chunk %d cannot be told"), Index));
			return false;
		}
		OutContribution.Bounds += ChunkBounds;
		AllBounds->Add(ChunkBounds);
	}
	if (OutContribution.Bounds.IsValid == 0)
	{
		Diagnostics.Error(ECustomNavDiagnosticCode::InvalidSubmission, StageName,
			TEXT("No chunk of the request holds any geometry; declare the tile empty if it has none"));
		return false;
	}
	OutContribution.ChunkBounds = AllBounds;
	return true;
}
