// Created by Stalker7274

#pragma once

#include "Data/Struct/CustomNavigationSourceKey.h"
#include "Data/Struct/CustomNavigationGeometryRequest.h"
#include "Data/Struct/CustomNavigationGeometryChunk.h"
#include "Data/Enums/CustomNavigationCollectStatus.h"
#include "Data/Struct/CustomNavigationGeometryProviderHandle.h"
#include "Geometry/CustomNavigationGeometryCollector.h"

/**
 * Source of navigation geometry.
 *
 * Threading: CollectGeometry is called on the GAME THREAD by UCustomNavigationWorldSubsystem, synchronously,
 * once per build. It may read the world, actors and components. It must copy everything into the collector
 * and never hand out pointers to live data. Providers are never called from the worker thread.
 *
 * Change notification: when a provider's geometry changes it must call
 * UCustomNavigationWorldSubsystem::InvalidateGeometry with the old and new bounds (or InvalidateAll).
 * Without that the coordinator cannot know a published mesh is out of date. This is a correctness contract:
 * a provider that cannot keep it must say so through ReportsGeometryChanges().
 */
class CUSTOMNAVIGATIONUNREAL_API ICustomNavGeometryProvider
{
public:
	virtual ~ICustomNavGeometryProvider() = default;

	virtual ECustomNavCollectStatus CollectGeometry(const FCustomNavGeometryRequest& Request,
	                                                FCustomNavGeometryCollector& Collector,
	                                                FCustomNavDiagnostics& Diagnostics) = 0;

	virtual FString GetDebugName() const { return TEXT("GeometryProvider"); }

	/**
	 * True only if every change of this provider's geometry is reported through InvalidateGeometry / InvalidateAll.
	 * Defaults to false: the coordinator then still builds, but adds a ProviderChangesNotReported warning and flags
	 * the result bDynamicCorrectnessUnsupported instead of silently presenting possibly stale data as current.
	 */
	virtual bool ReportsGeometryChanges() const { return false; }

	/**
	 * Called on the game thread when the origin of a world this provider is registered with moves, after the regions'
	 * bounds have moved and before they are rebuilt. Bounds passed to RequestRegionBuild from here must already be in
	 * the new frame; a FlushPendingBuilds from here returns at once and the build starts on the next scheduler pass. Offset is what the world added to every position (old origin - new origin). Providers that read live
	 * actor or component positions need nothing here; providers that keep world-space geometry must translate it.
	 */
	virtual void ApplyWorldOriginShift(const FVector& Offset) {}
};
