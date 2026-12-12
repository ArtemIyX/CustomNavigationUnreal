// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "UObject/ObjectKey.h"
#include "UObject/WeakObjectPtrTemplates.h"
#include "Geometry/CustomNavigationGeometryProvider.h"
#include "Subsystem/CustomNavigationDirtyBoundsQueue.h"
#include "Data/Enums/CustomNavigationMeshTriangleStatus.h"
#include "Data/Struct/CustomNavigationMeshTriangles.h"
#include "Data/Struct/CustomNavigationStaticMeshGeometry.h"
#include "Data/Struct/CustomNavigationStaticMeshProviderFilter.h"
#include "Data/Struct/CustomNavigationStaticMeshSource.h"

class AActor;
class FCustomNavTriangleBlocks;
class FCustomNavVertexRemap;
class UStaticMesh;
class UStaticMeshComponent;
struct FCustomNavCroppedChunk;

/**
 * Base of the providers that turn the collision of explicitly registered UStaticMeshComponents into navigation
 * geometry. It owns registration, change tracking, caching and collection; a backend only says how one component's
 * collision becomes triangles (ExtractGeometry). The core backend (FCustomNavStaticMeshGeometryProvider) reads the
 * complex collision triangles of the mesh asset; an opt-in plugin such as CustomNavigationChaos adds simple shapes
 * and registers its own backend through ICustomNavStaticMeshProviderFactory.
 *
 * Threading: weak pointers only, everything on the game thread, the worker only sees the copied triangles.
 * GatherChanges reports moved, rotated, scaled, re-meshed, filtered, unregistered and destroyed components (old and
 * new bounds); pass every returned box to UCustomNavigationWorldSubsystem::InvalidateGeometry.
 *
 * Instanced and spline mesh components are not supported: their collision is per instance or deformed along the
 * spline, which the mesh asset does not describe. Use IsSupportedComponent to filter them out.
 */
class CUSTOMNAVIGATIONUNREAL_API FCustomNavStaticMeshProviderBase : public ICustomNavGeometryProvider
{
public:
	/**
	 * @param InDomain Key domain. Providers with the same domain and filter deduplicate a component they both see.
	 * Complex-only output is keyed under GetComplexDomain() instead, whichever backend and domain produced it.
	 */
	explicit FCustomNavStaticMeshProviderBase(FName InDomain);

	/**
	 * Key domain of complex-only output (see ExtractsComplexOnly). Every backend reads the same asset triangles there,
	 * so providers with the same filter produce identical chunks, which the collector keeps once.
	 */
	[[nodiscard]] static FName GetComplexDomain();

	/** False for nullptr, an instanced static mesh component and a spline mesh component. */
	[[nodiscard]] static bool IsSupportedComponent(const UStaticMeshComponent* Component);

	/** Returns false for an unsupported component (see IsSupportedComponent) and one that is already registered. */
	bool RegisterComponent(UStaticMeshComponent* Component);
	/** Registers every supported static mesh component of the actor. Returns how many were added. */
	int32 RegisterActor(const AActor* Actor);
	/** Returns false if the component was not registered. */
	bool UnregisterComponent(const UStaticMeshComponent* Component);
	/** Unregisters every component of the actor. Returns how many were removed. */
	int32 UnregisterActor(const AActor* Actor);
	/** Unregisters every component; their last bounds are reported by the next GatherChanges. */
	void Clear();

	[[nodiscard]] bool IsRegistered(const UStaticMeshComponent* Component) const;
	[[nodiscard]] int32 NumComponents() const { return Entries.Num(); }
	/** Live registered components (destroyed ones are left out). */
	void GetRegisteredComponents(TArray<UStaticMeshComponent*>& OutComponents) const;

	void SetFilter(const FCustomNavStaticMeshProviderFilter& InFilter) { Filter = InFilter; }
	[[nodiscard]] const FCustomNavStaticMeshProviderFilter& GetFilter() const { return Filter; }
	[[nodiscard]] FName GetDomain() const { return Domain; }

	/**
	 * Compares every component with the state reported last time and returns the bounds that changed, plus the bounds
	 * queued by CollectGeometry and by unregistering since the last call. Forgets destroyed components. Returns the
	 * number of bounds added.
	 */
	int32 GatherChanges(TArray<FBox>& OutDirtyBounds);

	/** Set to true when the owner calls GatherChanges after every change (for example by polling it). */
	void SetReportsGeometryChanges(const bool bInReports) { bReportsChanges = bInReports; }

	virtual ECustomNavCollectStatus CollectGeometry(const FCustomNavGeometryRequest& Request,
		FCustomNavGeometryCollector& Collector, FCustomNavDiagnostics& Diagnostics) override final;
	virtual void DrainObservedChanges(TArray<FBox>& OutDirtyBounds) override final;
	virtual FString GetDebugName() const override;
	virtual bool ReportsGeometryChanges() const override final { return bReportsChanges; }
	/** Moves the reported and queued bounds into the new frame; the subsystem rebuilds every region anyway. */
	virtual void ApplyWorldOriginShift(const FVector& Offset) override final;

protected:
	/**
	 * World-space geometry of one component. Leave OutGeometry empty and add a diagnostic when the component has no
	 * usable collision. Called only when the component's revision changed since the last call.
	 */
	virtual void ExtractGeometry(const FCustomNavStaticMeshSource& Source, FCustomNavStaticMeshGeometry& OutGeometry,
		FCustomNavDiagnostics& Diagnostics) = 0;

	/** Component-space bounds of what ExtractGeometry returns; may be invalid. The default reads the complex triangles. */
	[[nodiscard]] virtual FBox ComputeLocalBounds(const FCustomNavStaticMeshSource& Source);

	/** Changes whenever the collision ExtractGeometry reads may change. The default covers the complex triangles. */
	[[nodiscard]] virtual uint64 ComputeCollisionStamp(const FCustomNavStaticMeshSource& Source) const;

	/**
	 * True when ExtractGeometry returns exactly what ExtractComplex returns for this source. That output does not
	 * depend on the backend, so it gets a backend-independent key, revision and bounds. The default covers ComplexOnly.
	 */
	[[nodiscard]] virtual bool ExtractsComplexOnly(const FCustomNavStaticMeshSource& Source) const;

	/**
	 * Complex collision triangles of the mesh asset, transformed to world space. Obstacle-only triangles (Area Null)
	 * mark the floor they cover; enclosed space gets no solid volume.
	 * Returns false (with a diagnostic) when the mesh has no triangles to read.
	 */
	bool ExtractComplex(const FCustomNavStaticMeshSource& Source, FCustomNavStaticMeshGeometry& OutGeometry,
		FCustomNavDiagnostics& Diagnostics);

	/** Component-space bounds of the complex triangles; invalid when there are none. */
	[[nodiscard]] FBox ComputeComplexLocalBounds(const FCustomNavStaticMeshSource& Source);

	/** "<component> (<mesh>)" for diagnostics. */
	[[nodiscard]] static FString DescribeSource(const FCustomNavStaticMeshSource& Source);
	[[nodiscard]] static FName GetCollectStage();

private:
	struct FMeshState
	{
		FCustomNavStaticMeshSource Source;
		FBox Bounds = FBox(ForceInit);
		uint64 Revision = 0;
	};

	struct FEntry
	{
		TWeakObjectPtr<UStaticMeshComponent> Component;
		FObjectKey ObjectKey;
		uint64 ObjectId = 0;
		/** Revision of the state last reported (by GatherChanges or queued by CollectGeometry); 0 = not usable then. */
		uint64 ReportedRevision = 0;
		FBox ReportedBounds = FBox(ForceInit);
		/** Revision CachedBounds were computed for; 0 = none. */
		uint64 BoundsRevision = 0;
		FBox CachedBounds = FBox(ForceInit);
		/** Revision the cached geometry was extracted for; 0 = none. */
		uint64 GeometryRevision = 0;
		ECustomNavMeshCollisionSource CachedCollisionSource = ECustomNavMeshCollisionSource::Default;
		FCustomNavStaticMeshGeometry CachedGeometry;
		TArray<uint8> CachedAreas;
		/** Built from CachedGeometry by its first crop; nullptr until then. */
		TSharedPtr<const FCustomNavTriangleBlocks> TriangleBlocks;
		/** Replayed on every collect, so a cached component keeps reporting its missing collision. */
		FCustomNavDiagnostics CachedDiagnostics;
	};

	struct FCachedTriangles
	{
		uint64 Stamp = 0;
		ECustomNavMeshTriangleStatus Status = ECustomNavMeshTriangleStatus::NoTriangles;
		FCustomNavMeshTriangles Triangles;
	};

	[[nodiscard]] bool ReadMeshState(FEntry& Entry, FMeshState& OutState);
	[[nodiscard]] bool ReadSource(const FEntry& Entry, FCustomNavStaticMeshSource& OutSource) const;
	[[nodiscard]] bool PassesFilter(const UStaticMeshComponent& Component) const;
	[[nodiscard]] uint64 ComputeRevision(const FCustomNavStaticMeshSource& Source) const;
	[[nodiscard]] uint64 ComputeKeyObjectId(uint64 ObjectId, ECustomNavMeshCollisionSource CollisionSource) const;
	/** The filter's collision source, or ComplexOnly for complex-only output, which every backend shares. */
	[[nodiscard]] static ECustomNavMeshCollisionSource GetKeyCollisionSource(const FCustomNavStaticMeshSource& Source);
	[[nodiscard]] uint64 ComputeKeyCollisionStamp(const FCustomNavStaticMeshSource& Source) const;
	[[nodiscard]] FBox ComputeBounds(const FCustomNavStaticMeshSource& Source);
	/** Adds the cached geometry, cut down to Request.KeepBounds when the component reaches past it. */
	[[nodiscard]] bool CollectComponent(FEntry& Entry, const FMeshState& State,
		const FCustomNavGeometryRequest& Request, FCustomNavGeometryCollector& Collector);
	/** Cuts the cached geometry down to KeepBounds. Returns false for malformed geometry, which is sent as it is. */
	[[nodiscard]] bool CropGeometry(FEntry& Entry, const FBox& KeepBounds, FCustomNavCroppedChunk& Out);
	void UpdateCachedGeometry(FEntry& Entry, const FMeshState& State);
	[[nodiscard]] const FCachedTriangles& FindTriangles(UStaticMesh& Mesh);
	static void AppendWorldTriangles(const FCustomNavMeshTriangles& Triangles, const FTransform& ComponentToWorld,
		FCustomNavStaticMeshGeometry& OutGeometry);
	static void ReportTriangleStatus(const FCustomNavStaticMeshSource& Source, ECustomNavMeshTriangleStatus Status,
		FCustomNavDiagnostics& Diagnostics);
	static void ReportState(
		FEntry& Entry, const FMeshState& State, uint64 CurrentRevision, TArray<FBox>& OutDirtyBounds);
	[[nodiscard]] int32 FindEntry(const UStaticMeshComponent* Component) const;
	void RemoveEntryAt(int32 Index);

	FName Domain;
	FCustomNavStaticMeshProviderFilter Filter;
	TArray<FEntry> Entries;
	TMap<FObjectKey, int32> EntryIndexByKey;
	/** Triangles of every mesh in use, shared by the components that use the same mesh. */
	TMap<FObjectKey, FCachedTriangles> TrianglesByMesh;
	/** Scratch memory shared by all crops; nullptr until the first one. */
	TSharedPtr<FCustomNavVertexRemap> VertexRemap;
	FCustomNavDirtyBoundsQueue QueuedBounds;
	uint8 bReportsChanges : 1 = false;
};
