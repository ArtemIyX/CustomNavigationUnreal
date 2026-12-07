// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "UObject/WeakObjectPtrTemplates.h"
#include "UObject/ObjectKey.h"
#include "Navigation/CustomNavigationGeometryProvider.h"
#include "Navigation/CustomNavigationStaticMeshProviderFilter.h"

class AActor;
class UBodySetup;
class UStaticMesh;
class UStaticMeshComponent;

/**
 * Provider that turns the collision of explicitly registered UStaticMeshComponents into navigation geometry.
 *
 * Collision, not render geometry, is used (see ECustomNavMeshCollisionSource): simple boxes, spheres, capsules and
 * convex hulls of the mesh's body setup, or its complex (per-poly) triangle collision. Tapered capsules and level sets
 * are skipped with an UnsupportedCollision warning; a component without usable collision gets a CollisionUnavailable
 * warning and contributes nothing. Every shape uses the component's full world transform (location, rotation,
 * non-uniform and mirroring scale). Each simple shape is a closed convex solid, so it also gets a solid volume and a
 * floor running through it does not stay walkable inside; complex collision has no inside and gets none.
 *
 * Registration, change tracking and the threading rules are those of FCustomNavBoxGeometryProvider: weak pointers
 * only, everything on the game thread, the worker only sees the copied triangles. GatherChanges reports moved,
 * rotated, scaled, re-meshed, filtered, unregistered and destroyed components (old and new bounds); pass every
 * returned box to UCustomNavigationWorldSubsystem::InvalidateGeometry.
 */
class CUSTOMNAVIGATIONUNREAL_API FCustomNavStaticMeshGeometryProvider : public ICustomNavGeometryProvider
{
public:
	/** @param InDomain Key domain. Providers with the same domain deduplicate a component they both see. */
	explicit FCustomNavStaticMeshGeometryProvider(FName InDomain = TEXT("StaticMeshComponent"));

	/**
	 * Returns false for nullptr, a component that is already registered, and an instanced static mesh component
	 * (its collision is per instance, which this provider does not read).
	 */
	bool RegisterComponent(UStaticMeshComponent* Component);
	/** Registers every non-instanced static mesh component of the actor. Returns how many were added. */
	int32 RegisterActor(const AActor* Actor);
	/** Returns false if the component was not registered. */
	bool UnregisterComponent(const UStaticMeshComponent* Component);
	/** Unregisters every component of the actor. Returns how many were removed. */
	int32 UnregisterActor(const AActor* Actor);
	/** Unregisters every component; their last bounds are reported by the next GatherChanges. */
	void Clear();

	bool IsRegistered(const UStaticMeshComponent* Component) const;
	int32 NumComponents() const { return Entries.Num(); }
	/** Live registered components (destroyed ones are left out). */
	void GetRegisteredComponents(TArray<UStaticMeshComponent*>& OutComponents) const;

	void SetFilter(const FCustomNavStaticMeshProviderFilter& InFilter) { Filter = InFilter; }
	const FCustomNavStaticMeshProviderFilter& GetFilter() const { return Filter; }

	/**
	 * Compares every component with the state reported last time and returns the bounds that changed, plus the bounds
	 * queued by CollectGeometry and by unregistering since the last call. Forgets destroyed components. Returns the
	 * number of bounds added.
	 */
	int32 GatherChanges(TArray<FBox>& OutDirtyBounds);

	/** Set to true when the owner calls GatherChanges after every change (for example by polling it). */
	void SetReportsGeometryChanges(const bool bInReports) { bReportsChanges = bInReports; }

	virtual ECustomNavCollectStatus CollectGeometry(const FCustomNavGeometryRequest& Request,
		FCustomNavGeometryCollector& Collector, FCustomNavDiagnostics& Diagnostics) override;
	virtual FString GetDebugName() const override;
	virtual bool ReportsGeometryChanges() const override { return bReportsChanges; }
	/** Moves the reported and queued bounds into the new frame; the subsystem rebuilds every region anyway. */
	virtual void ApplyWorldOriginShift(const FVector& Offset) override;

private:
	/** Copy of what one usable component contributes, read on the game thread. */
	struct FMeshState
	{
		FTransform ComponentToWorld;
		UStaticMesh* Mesh = nullptr;
		UBodySetup* BodySetup = nullptr;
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
	};

	[[nodiscard]] bool ReadMeshState(const UStaticMeshComponent* Component, FMeshState& OutState) const;
	[[nodiscard]] bool PassesFilter(const UStaticMeshComponent& Component) const;
	[[nodiscard]] uint64 ComputeRevision(const FMeshState& State) const;
	[[nodiscard]] static FBox ComputeBounds(const UStaticMeshComponent& Component, const FMeshState& State);
	/** False only when the collector rejected the geometry; missing collision is a warning, not a failure. */
	[[nodiscard]] bool CollectComponent(const FEntry& Entry, const FMeshState& State,
		const FCustomNavGeometryRequest& Request, FCustomNavGeometryCollector& Collector,
		FCustomNavDiagnostics& Diagnostics) const;
	static void ReportState(
		FEntry& Entry, const FMeshState& State, uint64 CurrentRevision, TArray<FBox>& OutDirtyBounds);
	[[nodiscard]] int32 FindEntry(const UStaticMeshComponent* Component) const;
	void RemoveEntryAt(int32 Index);
	void QueueDirtyBounds(const FBox& Bounds);
	void QueueAllDirtyBounds(TArray<FBox>& InOutBounds);
	[[nodiscard]] static uint64 ComputeObjectId(const UObject& Object);
	[[nodiscard]] static FName GetCollectStage();

	/** Above this many queued bounds they are merged into one box, so a provider nobody polls stays bounded. */
	static constexpr int32 MaxQueuedBounds = 256;
	/** The serial number takes the upper half of an object id, the object index the lower half. */
	static constexpr uint32 ObjectIdSerialShift = 32;

	FName Domain;
	FCustomNavStaticMeshProviderFilter Filter;
	TArray<FEntry> Entries;
	TMap<FObjectKey, int32> EntryIndexByKey;
	TArray<FBox> QueuedBounds;
	bool bReportsChanges = false;
};
