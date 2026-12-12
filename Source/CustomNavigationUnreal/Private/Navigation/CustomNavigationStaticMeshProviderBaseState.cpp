// Created by Stalker7274

#include "Navigation/CustomNavigationStaticMeshProviderBase.h"
#include "Navigation/CustomNavigationBodySetupFields.h"
#include "Navigation/CustomNavigationChunkCropper.h"
#include "Navigation/CustomNavigationCropSource.h"
#include "Navigation/CustomNavigationCroppedChunk.h"
#include "Navigation/CustomNavigationObjectIds.h"
#include "Navigation/CustomNavigationStaticMeshTriangleReader.h"
#include "Navigation/CustomNavigationVertexRemap.h"
#include "Navigation/Internal/CustomNavigationTriangleBlocks.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"

ECustomNavCollectStatus FCustomNavStaticMeshProviderBase::CollectGeometry(const FCustomNavGeometryRequest& Request,
	FCustomNavGeometryCollector& Collector, FCustomNavDiagnostics& Diagnostics)
{
	check(IsInGameThread());
	TArray<FBox> NewDirtyBounds;
	for (FEntry& Entry : Entries)
	{
		FMeshState State;
		const bool bIsUsable = ReadMeshState(Entry, State);
		// The build captures this state, so the next GatherChanges must compare against it, not the last poll.
		ReportState(Entry, State, bIsUsable ? State.Revision : 0, NewDirtyBounds);
		QueuedBounds.AddAll(NewDirtyBounds);
		if (!bIsUsable)
		{
			continue;
		}
		if (Request.WorldBounds.IsValid && !State.Bounds.Intersect(Request.WorldBounds))
		{
			continue;
		}
		UpdateCachedGeometry(Entry, State);
		Diagnostics.Append(Entry.CachedDiagnostics);
		if (!CollectComponent(Entry, State, Request, Collector))
		{
			return ECustomNavCollectStatus::Failed;
		}
	}
	return ECustomNavCollectStatus::Success;
}

bool FCustomNavStaticMeshProviderBase::CollectComponent(FEntry& Entry, const FMeshState& State,
	const FCustomNavGeometryRequest& Request, FCustomNavGeometryCollector& Collector)
{
	const FCustomNavStaticMeshGeometry& Geometry = Entry.CachedGeometry;
	if (Geometry.Indices.IsEmpty() && Geometry.SolidVolumes.IsEmpty())
	{
		return true;
	}
	const FBox& KeepBounds = Request.KeepBounds;
	FCustomNavCroppedChunk Cropped;
	const bool bNeedsCrop = KeepBounds.IsValid && !KeepBounds.IsInside(State.Bounds);
	if (!bNeedsCrop || !CropGeometry(Entry, KeepBounds, Cropped))
	{
		return Collector.AddChunkWithVolumes(State.Source.Key, State.Revision, Geometry.Vertices, Geometry.Indices,
			Entry.CachedAreas, Geometry.SolidVolumes);
	}
	const FCustomNavStaticMeshGeometry& Kept = Cropped.Geometry;
	if (Kept.Indices.IsEmpty() && Kept.SolidVolumes.IsEmpty())
	{
		return true;
	}
	return Collector.AddChunkWithVolumes(
		State.Source.Key, State.Revision, Kept.Vertices, Kept.Indices, Cropped.Areas, Kept.SolidVolumes);
}

bool FCustomNavStaticMeshProviderBase::CropGeometry(FEntry& Entry, const FBox& KeepBounds, FCustomNavCroppedChunk& Out)
{
	if (!Entry.TriangleBlocks)
	{
		if (!FCustomNavChunkCropper::IsWellFormed(Entry.CachedGeometry, Entry.CachedAreas))
		{
			return false;
		}
		Entry.TriangleBlocks = MakeShared<FCustomNavTriangleBlocks>(Entry.CachedGeometry);
	}
	const FCustomNavCropSource Source{Entry.CachedGeometry, Entry.CachedAreas, *Entry.TriangleBlocks};
	if (!VertexRemap)
	{
		VertexRemap = MakeShared<FCustomNavVertexRemap>();
	}
	FCustomNavChunkCropper::Crop(Source, KeepBounds, *VertexRemap, Out);
	return true;
}

void FCustomNavStaticMeshProviderBase::UpdateCachedGeometry(FEntry& Entry, const FMeshState& State)
{
	// Equivalent complex chunks share a revision, but extraction diagnostics depend on the requested mode.
	if (Entry.GeometryRevision == State.Revision && Entry.CachedCollisionSource == State.Source.CollisionSource)
	{
		return;
	}
	Entry.CachedGeometry = FCustomNavStaticMeshGeometry();
	Entry.CachedDiagnostics = FCustomNavDiagnostics();
	Entry.CachedAreas.Reset();
	Entry.TriangleBlocks.Reset();
	ExtractGeometry(State.Source, Entry.CachedGeometry, Entry.CachedDiagnostics);
	if (Filter.Area != CustomNavigation::Area::Walkable)
	{
		Entry.CachedAreas.Init(Filter.Area, Entry.CachedGeometry.Indices.Num() / 3);
	}
	Entry.GeometryRevision = State.Revision;
	Entry.CachedCollisionSource = State.Source.CollisionSource;
}

bool FCustomNavStaticMeshProviderBase::ReadMeshState(FEntry& Entry, FMeshState& OutState)
{
	if (!ReadSource(Entry, OutState.Source))
	{
		return false;
	}
	OutState.Revision = ComputeRevision(OutState.Source);
	if (Entry.BoundsRevision != OutState.Revision)
	{
		Entry.CachedBounds = ComputeBounds(OutState.Source);
		Entry.BoundsRevision = OutState.Revision;
	}
	OutState.Bounds = Entry.CachedBounds;
	return true;
}

bool FCustomNavStaticMeshProviderBase::ReadSource(const FEntry& Entry, FCustomNavStaticMeshSource& OutSource) const
{
	const UStaticMeshComponent* Component = Entry.Component.Get();
	if (!IsValid(Component) || !Component->IsRegistered() || Component->IsBeingDestroyed() || !PassesFilter(*Component))
	{
		return false;
	}
	UStaticMesh* Mesh = Component->GetStaticMesh();
	// Its collision and bounds are not known until the build finishes; the finished mesh then shows up as a change.
	if (Mesh && FCustomNavStaticMeshTriangleReader::IsCompiling(*Mesh))
	{
		return false;
	}
	OutSource.Component = Component;
	OutSource.Mesh = Mesh;
	OutSource.BodySetup = Mesh ? Mesh->GetBodySetup() : nullptr;
	OutSource.ComponentToWorld = Component->GetComponentTransform();
	OutSource.CollisionSource = Filter.CollisionSource;
	OutSource.Area = Filter.Area;
	OutSource.bIsComplexOnly = ExtractsComplexOnly(OutSource);
	const FName KeyDomain = OutSource.bIsComplexOnly ? GetComplexDomain() : Domain;
	OutSource.Key =
		FCustomNavSourceKey(KeyDomain, ComputeKeyObjectId(Entry.ObjectId, GetKeyCollisionSource(OutSource)));
	return true;
}

bool FCustomNavStaticMeshProviderBase::PassesFilter(const UStaticMeshComponent& Component) const
{
	if (Filter.bSkipWithoutCollision && Component.GetCollisionEnabled() == ECollisionEnabled::NoCollision)
	{
		return false;
	}
	if (Filter.bSkipHiddenInGame && Component.bHiddenInGame)
	{
		return false;
	}
	return true;
}

uint64 FCustomNavStaticMeshProviderBase::ComputeRevision(const FCustomNavStaticMeshSource& Source) const
{
	const FVector Location = Source.ComponentToWorld.GetLocation();
	const FQuat Rotation = Source.ComponentToWorld.GetRotation();
	const FVector Scale = Source.ComponentToWorld.GetScale3D();
	const UBodySetup* BodySetup = Source.BodySetup;
	const double Values[] = {
		Location.X,
		Location.Y,
		Location.Z,
		Rotation.X,
		Rotation.Y,
		Rotation.Z,
		Rotation.W,
		Scale.X,
		Scale.Y,
		Scale.Z,
		static_cast<double>(Source.Area),
		static_cast<double>(GetKeyCollisionSource(Source)),
		static_cast<double>(FCustomNavBodySetupFields::GetTraceFlagValue(BodySetup)),
	};
	// Ids are hashed apart from the doubles, which cannot hold 64 bits exactly.
	const uint64 Ids[] = {
		Source.Mesh ? FCustomNavObjectIds::Compute(*Source.Mesh) : 0,
		FCustomNavBodySetupFields::ComputeObjectId(BodySetup),
		ComputeKeyCollisionStamp(Source),
	};
	const uint64 ValuesHash = CityHash64(reinterpret_cast<const char*>(Values), sizeof(Values));
	const uint64 Hash = CityHash64WithSeed(reinterpret_cast<const char*>(Ids), sizeof(Ids), ValuesHash);
	// 0 means "not usable" in FEntry::ReportedRevision.
	return Hash != 0 ? Hash : 1;
}

uint64 FCustomNavStaticMeshProviderBase::ComputeKeyObjectId(
	const uint64 ObjectId, const ECustomNavMeshCollisionSource CollisionSource) const
{
	// Two providers with different filters see different geometry of one component; with the filter in the key they
	// contribute side by side instead of conflicting, while identical providers still deduplicate.
	const uint8 FilterValues[] = {Filter.Area, static_cast<uint8>(CollisionSource)};
	return CityHash64WithSeed(reinterpret_cast<const char*>(FilterValues), sizeof(FilterValues), ObjectId);
}

ECustomNavMeshCollisionSource FCustomNavStaticMeshProviderBase::GetKeyCollisionSource(
	const FCustomNavStaticMeshSource& Source)
{
	return Source.bIsComplexOnly ? ECustomNavMeshCollisionSource::ComplexOnly : Source.CollisionSource;
}

uint64 FCustomNavStaticMeshProviderBase::ComputeKeyCollisionStamp(const FCustomNavStaticMeshSource& Source) const
{
	// A backend's own stamp may cover collision it does not read for complex-only output; the revision of identical
	// chunks must match across backends for the collector to keep them once.
	if (Source.bIsComplexOnly)
	{
		return FCustomNavStaticMeshProviderBase::ComputeCollisionStamp(Source);
	}
	return ComputeCollisionStamp(Source);
}

FBox FCustomNavStaticMeshProviderBase::ComputeBounds(const FCustomNavStaticMeshSource& Source)
{
	// Equal bounds give identical complex-only chunks the same crop in every backend.
	FBox LocalBounds = Source.bIsComplexOnly ? ComputeComplexLocalBounds(Source) : ComputeLocalBounds(Source);
	if (Source.Mesh)
	{
		LocalBounds += Source.Mesh->GetBoundingBox();
	}
	if (!LocalBounds.IsValid)
	{
		return Source.Component->Bounds.GetBox();
	}
	return LocalBounds.TransformBy(Source.ComponentToWorld);
}

FBox FCustomNavStaticMeshProviderBase::ComputeLocalBounds(const FCustomNavStaticMeshSource& Source)
{
	return ComputeComplexLocalBounds(Source);
}

uint64 FCustomNavStaticMeshProviderBase::ComputeCollisionStamp(const FCustomNavStaticMeshSource& Source) const
{
	return Source.Mesh ? FCustomNavStaticMeshTriangleReader::ComputeStamp(*Source.Mesh) : 0;
}

bool FCustomNavStaticMeshProviderBase::ExtractsComplexOnly(const FCustomNavStaticMeshSource& Source) const
{
	return Source.CollisionSource == ECustomNavMeshCollisionSource::ComplexOnly;
}

FName FCustomNavStaticMeshProviderBase::GetComplexDomain()
{
	static const FName ComplexDomain(TEXT("StaticMeshComplex"));
	return ComplexDomain;
}

FString FCustomNavStaticMeshProviderBase::DescribeSource(const FCustomNavStaticMeshSource& Source)
{
	return FString::Printf(TEXT("%s (%s)"), *GetNameSafe(Source.Component), *GetNameSafe(Source.Mesh));
}

FName FCustomNavStaticMeshProviderBase::GetCollectStage()
{
	static const FName StageCollect(TEXT("Collect"));
	return StageCollect;
}
