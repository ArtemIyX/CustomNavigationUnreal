// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "UObject/WeakObjectPtrTemplates.h"
#include "UObject/ObjectKey.h"
#include "Navigation/CustomNavigationGeometryProvider.h"
#include "Navigation/CustomNavigationBoxProviderFilter.h"

class AActor;
class UBoxComponent;

/**
 * Provider that turns explicitly registered UBoxComponents into closed box geometry.
 *
 * Each box uses its real world transform (location, rotation, non-uniform and mirroring scale) and its unscaled extent.
 * A negative extent component is treated as its absolute value. When one box axis is vertical, the inside of the box
 * is also sent as a solid volume, so a floor inside the box (down to about one cell below its bottom) does not become
 * navmesh. Tilted boxes still block, but a floor running under them can stay walkable inside.
 *
 * The provider only holds weak pointers. Destroyed, unregistered or filtered components are skipped by CollectGeometry
 * and reported by GatherChanges. Every function, CollectGeometry included, must run on the game thread; the worker
 * only ever sees the copied triangles.
 *
 * CollectGeometry reads the live components. When it sees a state that GatherChanges has not reported yet, it records
 * that state as reported and queues the old and the new bounds for the next GatherChanges. So whatever a build
 * captured is always compared with the next poll, and a box that moved away and back between polls is still rebuilt.
 * When a build captures a state that is newer than the last poll, the next GatherChanges returns it once more even if
 * nothing moved since: one extra rebuild, which keeps the area the box left from going stale.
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
	 * Also returns the bounds queued by CollectGeometry since the last call. Forgets destroyed boxes. Returns the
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
		FObjectKey ObjectKey;
		uint64 ObjectId = 0;
		/** Revision of the state last reported (by GatherChanges or queued by CollectGeometry); 0 = not usable then. */
		uint64 ReportedRevision = 0;
		FBox ReportedBounds = FBox(ForceInit);
	};

	[[nodiscard]] bool ReadBoxState(const UBoxComponent* Box, FBoxState& OutState) const;
	[[nodiscard]] bool PassesFilter(const UBoxComponent& Box) const;
	[[nodiscard]] uint64 ComputeRevision(const FTransform& BoxToWorld, const FVector& Extent) const;
	/** Records the current state as reported and adds the old and the new bounds if it changed. */
	static void ReportState(
		FEntry& Entry, const FBoxState& State, uint64 CurrentRevision, TArray<FBox>& OutDirtyBounds);
	[[nodiscard]] int32 FindEntry(const UBoxComponent* Box) const;
	void RemoveEntryAt(int32 Index);
	void QueueDirtyBounds(const FBox& Bounds);
	/** Queues every bounds of the array and empties it. */
	void QueueAllDirtyBounds(TArray<FBox>& InOutBounds);
	[[nodiscard]] static uint64 ComputeObjectId(const UBoxComponent& Box);

	/** Above this many queued bounds they are merged into one box, so a provider nobody polls stays bounded. */
	static constexpr int32 MaxQueuedBounds = 256;
	/** The serial number takes the upper half of an object id, the object index the lower half. */
	static constexpr uint32 ObjectIdSerialShift = 32;

	FName Domain;
	FCustomNavBoxProviderFilter Filter;
	TArray<FEntry> Entries;
	TMap<FObjectKey, int32> EntryIndexByKey;
	/** Bounds of removed boxes and of changes seen by CollectGeometry, returned by the next GatherChanges. */
	TArray<FBox> QueuedBounds;
	bool bReportsChanges = false;
};
