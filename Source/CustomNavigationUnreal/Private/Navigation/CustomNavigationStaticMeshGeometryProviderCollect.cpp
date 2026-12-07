// Created by Stalker7274

#include "Navigation/CustomNavigationStaticMeshGeometryProvider.h"
#include "Navigation/CustomNavigationCollisionExtractParams.h"
#include "Navigation/CustomNavigationCollisionGeometry.h"
#include "Navigation/CustomNavigationStaticMeshCollision.h"
#include "Chaos/TriangleMeshImplicitObject.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "PhysicsEngine/BodySetup.h"

ECustomNavCollectStatus FCustomNavStaticMeshGeometryProvider::CollectGeometry(const FCustomNavGeometryRequest& Request,
	FCustomNavGeometryCollector& Collector, FCustomNavDiagnostics& Diagnostics)
{
	check(IsInGameThread());
	TArray<FBox> NewDirtyBounds;
	for (FEntry& Entry : Entries)
	{
		FMeshState State;
		const bool bIsUsable = ReadMeshState(Entry.Component.Get(), State);
		// The build captures this state, so the next GatherChanges must compare against it, not the last poll.
		ReportState(Entry, State, bIsUsable ? State.Revision : 0, NewDirtyBounds);
		QueueAllDirtyBounds(NewDirtyBounds);
		if (!bIsUsable)
		{
			continue;
		}
		if (Request.WorldBounds.IsValid && !State.Bounds.Intersect(Request.WorldBounds))
		{
			continue;
		}
		if (!CollectComponent(Entry, State, Request, Collector, Diagnostics))
		{
			return ECustomNavCollectStatus::Failed;
		}
	}
	return ECustomNavCollectStatus::Success;
}

bool FCustomNavStaticMeshGeometryProvider::CollectComponent(const FEntry& Entry, const FMeshState& State,
	const FCustomNavGeometryRequest& Request, FCustomNavGeometryCollector& Collector,
	FCustomNavDiagnostics& Diagnostics) const
{
	const FCustomNavSourceKey Key(Domain, Entry.ObjectId);
	const FString SourceName = GetNameSafe(Entry.Component.Get());
	if (!State.BodySetup)
	{
		Diagnostics.Warning(ECustomNavDiagnosticCode::CollisionUnavailable, GetCollectStage(),
			FString::Printf(TEXT("%s has no static mesh or no body setup"), *SourceName), Key.ToString());
		return true;
	}
	// Complex collision is cooked lazily in the editor; this is the same call the physics state makes.
	if (!State.BodySetup->bCreatedPhysicsMeshes)
	{
		State.BodySetup->CreatePhysicsMeshes();
	}

	FCustomNavCollisionExtractParams Params;
	Params.BodySetup = State.BodySetup;
	Params.ComponentToWorld = State.ComponentToWorld;
	Params.Source = Filter.CollisionSource;
	Params.Area = Filter.Area;
	Params.MaxSlopeDegrees = Request.MaxSlopeDegrees;
	FCustomNavCollisionGeometry Geometry;
	FCustomNavStaticMeshCollision::Extract(Params, Geometry);

	if (Geometry.NumUnsupportedElements > 0)
	{
		Diagnostics.Warning(ECustomNavDiagnosticCode::UnsupportedCollision, GetCollectStage(),
			FString::Printf(
				TEXT("%s: %d collision elements of an unsupported kind skipped (tapered capsule, level set)"),
				*SourceName, Geometry.NumUnsupportedElements),
			Key.ToString());
	}
	if (Geometry.Kind == ECustomNavCollisionKind::None)
	{
		Diagnostics.Warning(ECustomNavDiagnosticCode::CollisionUnavailable, GetCollectStage(),
			FString::Printf(TEXT("%s (%s) has no usable %s collision"), *SourceName, *GetNameSafe(State.Mesh),
				*StaticEnum<ECustomNavMeshCollisionSource>()->GetNameStringByValue(
					static_cast<int64>(Filter.CollisionSource))),
			Key.ToString());
		return true;
	}
	if (Geometry.bFellBackToComplex)
	{
		Diagnostics.Add(ECustomNavDiagnosticSeverity::Info, ECustomNavDiagnosticCode::CollisionUnavailable,
			GetCollectStage(),
			FString::Printf(
				TEXT("%s (%s) has no simple collision; complex collision used"), *SourceName, *GetNameSafe(State.Mesh)),
			Key.ToString());
	}

	TArray<uint8> TriangleAreas;
	if (Filter.Area != CustomNavigation::Area::Walkable)
	{
		TriangleAreas.Init(Filter.Area, Geometry.Indices.Num() / 3);
	}
	// The walkable top of a simple shape depends on the region's slope, so the chunk revision does too.
	const uint64 ChunkRevision = CityHash64WithSeed(
		reinterpret_cast<const char*>(&Request.MaxSlopeDegrees), sizeof(Request.MaxSlopeDegrees), State.Revision);
	return Collector.AddChunkWithVolumes(
		Key, ChunkRevision, Geometry.Vertices, Geometry.Indices, TriangleAreas, Geometry.SolidVolumes);
}

bool FCustomNavStaticMeshGeometryProvider::ReadMeshState(
	const UStaticMeshComponent* Component, FMeshState& OutState) const
{
	if (!IsValid(Component) || !Component->IsRegistered() || Component->IsBeingDestroyed() || !PassesFilter(*Component))
	{
		return false;
	}
	OutState.ComponentToWorld = Component->GetComponentTransform();
	OutState.Mesh = Component->GetStaticMesh();
	OutState.BodySetup = OutState.Mesh ? OutState.Mesh->GetBodySetup() : nullptr;
	OutState.Bounds = ComputeBounds(*Component, OutState);
	OutState.Revision = ComputeRevision(OutState);
	return true;
}

bool FCustomNavStaticMeshGeometryProvider::PassesFilter(const UStaticMeshComponent& Component) const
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

FBox FCustomNavStaticMeshGeometryProvider::ComputeBounds(const UStaticMeshComponent& Component, const FMeshState& State)
{
	FBox LocalBounds(ForceInit);
	if (State.Mesh)
	{
		LocalBounds += State.Mesh->GetBoundingBox();
	}
	if (State.BodySetup)
	{
		// Collision may stick out of the render bounds.
		LocalBounds += State.BodySetup->AggGeom.CalcAABB(FTransform::Identity);
		for (const Chaos::FTriangleMeshImplicitObjectPtr& TriangleMesh : State.BodySetup->TriMeshGeometries)
		{
			if (TriangleMesh.IsValid())
			{
				const Chaos::FAABB3 Box = TriangleMesh->BoundingBox();
				LocalBounds += FBox(FVector(Box.Min()), FVector(Box.Max()));
			}
		}
	}
	if (!LocalBounds.IsValid)
	{
		return Component.Bounds.GetBox();
	}
	return LocalBounds.TransformBy(State.ComponentToWorld);
}

uint64 FCustomNavStaticMeshGeometryProvider::ComputeRevision(const FMeshState& State) const
{
	const FVector Location = State.ComponentToWorld.GetLocation();
	const FQuat Rotation = State.ComponentToWorld.GetRotation();
	const FVector Scale = State.ComponentToWorld.GetScale3D();
	const UBodySetup* BodySetup = State.BodySetup;
	const FGuid BodySetupGuid = BodySetup ? BodySetup->BodySetupGuid : FGuid();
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
		static_cast<double>(Filter.Area),
		static_cast<double>(Filter.CollisionSource),
		static_cast<double>(BodySetup ? static_cast<int32>(BodySetup->GetCollisionTraceFlag()) : 0),
		static_cast<double>(BodySetup ? BodySetup->AggGeom.GetElementCount() : 0),
	};
	// Ids are hashed apart from the doubles, which cannot hold 64 bits exactly.
	const uint64 Ids[] = {
		State.Mesh ? ComputeObjectId(*State.Mesh) : 0,
		BodySetup ? ComputeObjectId(*BodySetup) : 0,
		GetTypeHash(BodySetupGuid),
	};
	const uint64 ValuesHash = CityHash64(reinterpret_cast<const char*>(Values), sizeof(Values));
	const uint64 Hash = CityHash64WithSeed(reinterpret_cast<const char*>(Ids), sizeof(Ids), ValuesHash);
	// 0 means "not usable" in FEntry::ReportedRevision.
	return Hash != 0 ? Hash : 1;
}

FName FCustomNavStaticMeshGeometryProvider::GetCollectStage()
{
	static const FName StageCollect(TEXT("Collect"));
	return StageCollect;
}
