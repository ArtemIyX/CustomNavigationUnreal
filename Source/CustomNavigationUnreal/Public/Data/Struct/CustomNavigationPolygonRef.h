// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"

/**
 * Names one polygon of one published mesh revision. Every publication assembles a new Detour navmesh and polygon ids are
 * reused, so a query accepts a reference only on the revision it names. Revisions are counted per FCustomNavRuntime, so
 * a reference is meaningful only to the runtime that returned it.
 */
struct FCustomNavPolygonRef
{
	using FRevision = uint64;
	using FPolygonId = uint64;

	static constexpr FPolygonId InvalidPolygon = 0;

	/** Revision of the mesh the polygon belongs to. */
	FRevision Revision = 0;
	/** Detour polygon reference within that mesh. */
	FPolygonId Polygon = InvalidPolygon;

	[[nodiscard]] bool IsSet() const { return Polygon != InvalidPolygon; }
	bool operator==(const FCustomNavPolygonRef& Other) const
	{
		return Revision == Other.Revision && Polygon == Other.Polygon;
	}
	friend uint32 GetTypeHash(const FCustomNavPolygonRef& Ref)
	{
		return HashCombine(GetTypeHash(Ref.Revision), GetTypeHash(Ref.Polygon));
	}
};
