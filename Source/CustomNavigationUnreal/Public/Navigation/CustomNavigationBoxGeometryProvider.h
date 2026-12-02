// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "UObject/WeakObjectPtrTemplates.h"
#include "Navigation/CustomNavigationGeometryProvider.h"
#include "Navigation/CustomNavigationBoxProviderFilter.h"

class AActor;
class UBoxComponent;

/**
 * Provider that turns explicitly registered UBoxComponents into closed box geometry.
 *
 * Each box uses its real world transform (location, rotation, non-uniform and mirroring scale) and its unscaled extent.
 * When one box axis is vertical, the inside of the box is also sent as a solid volume, so the floor under the box
 * never becomes navmesh. Tilted boxes still block, but a floor running under them can stay walkable inside.
 *
 * The provider only holds weak pointers. Destroyed, unregistered or filtered components are skipped by CollectGeometry
 * and reported by GatherChanges. Every function, CollectGeometry included, must run on the game thread; the worker
 * only ever sees the copied triangles.
 *
 * The provider does not know the subsystem. After registering, unregistering, moving or resizing boxes, call
 * GatherChanges and pass every returned box to UCustomNavigationWorldSubsystem::InvalidateGeometry.
 */
class CUSTOMNAVIGATIONUNREAL_API FCustomNavBoxGeometryProvider : public ICustomNavGeometryProvider
{
public:
	/** @param InDomain Key domain. Providers with the same domain deduplicate a box they both see. */
	explicit FCustomNavBoxGeometryProvider(FName InDomain = TEXT("BoxComponent"));

	/** Returns false for nullptr or a box that is already registered. */
	bool RegisterBox(UBoxComponent* Box);
	/** Registers every box component of the actor. Returns how many were added. */
	int32 RegisterActor(const AActor* Actor);
	/** Returns false if the box was not registered. */
	bool UnregisterBox(const UBoxComponent* Box);
	/** Unregisters every box component of the actor. Returns how many were removed. */
	int32 UnregisterActor(const AActor* Actor);
	/** Unregisters every box; their last bounds are reported by the next GatherChanges. */
	void Clear();

	bool IsRegistered(const UBoxComponent* Box) const;
	int32 NumBoxes() const { return Entries.Num(); }
	/** Live registered boxes (destroyed ones are left out). */
	void GetRegisteredBoxes(TArray<UBoxComponent*>& OutBoxes) const;

	void SetFilter(const FCustomNavBoxProviderFilter& InFilter) { Filter = InFilter; }
	const FCustomNavBoxProviderFilter& GetFilter() const { return Filter; }

	/**
	 * Compares every box with the state reported last time and returns the bounds that changed: the old and the new
	 * bounds of a moved or resized box, the bounds of a new box, and the last bounds of a removed or destroyed box.
	 * Forgets destroyed boxes. Returns the number of bounds added.
	 */
	int32 GatherChanges(TArray<FBox>& OutDirtyBounds);

	/** Set to true when the owner calls GatherChanges after every change (for example by polling it). */
	void SetReportsGeometryChanges(const bool bInReports) { bReportsChanges = bInReports; }

	virtual ECustomNavCollectStatus CollectGeometry(const FCustomNavGeometryRequest& Request,
		FCustomNavGeometryCollector& Collector, FCustomNavDiagnostics& Diagnostics) override;
	virtual FString GetDebugName() const override;
	virtual bool ReportsGeometryChanges() const override { return bReportsChanges; }

private:
	/** Copy of one usable box, read on the game thread. */
	struct FBoxState
	{
		FTransform BoxToWorld;
		FVector Extent = FVector::ZeroVector;
		FBox Bounds = FBox(ForceInit);
		uint64 Revision = 0;
	};

	struct FEntry
	{
		TWeakObjectPtr<UBoxComponent> Box;
		uint64 ObjectId = 0;
		/** Revision of the state last returned by GatherChanges; 0 = the box was not usable then. */
		uint64 ReportedRevision = 0;
		FBox ReportedBounds = FBox(ForceInit);
	};

	[[nodiscard]] bool ReadBoxState(const UBoxComponent* Box, FBoxState& OutState) const;
	[[nodiscard]] bool PassesFilter(const UBoxComponent& Box) const;
	[[nodiscard]] uint64 ComputeRevision(const FTransform& BoxToWorld, const FVector& Extent) const;
	int32 FindEntry(const UBoxComponent* Box) const;
	void RemoveEntryAt(int32 Index);
	static uint64 ComputeObjectId(const UBoxComponent& Box);

	FName Domain;
	FCustomNavBoxProviderFilter Filter;
	TArray<FEntry> Entries;
	/** Last reported bounds of boxes removed since the previous GatherChanges. */
	TArray<FBox> RemovedBounds;
	bool bReportsChanges = false;
};
