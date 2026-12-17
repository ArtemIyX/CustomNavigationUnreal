// Created by Stalker7274

#pragma once

#include "CoreMinimal.h"
#include "Data/Enums/CustomNavigationQueryStatus.h"
#include "Data/Struct/CustomNavigationPolygonRef.h"

/** Output of a raycast, collected with FCustomNavRuntime::CollectRaycasts. Only Success sets the fields below Revision. */
struct FCustomNavRaycastResult
{
	ECustomNavQueryStatus Status = ECustomNavQueryStatus::None;
	/** Revision of the navmesh the query ran on; 0 when no navmesh was used. */
	uint64 Revision = 0;
	/** The trace met a walkability boundary (a mesh edge or a polygon the filter excludes) before End. */
	uint8 bIsBlocked : 1 = 0;
	/**
	 * How far the trace got along the segment from the start's point on the navmesh to End, measured on X and Y:
	 * 1 when it is clear, the boundary's position when blocked.
	 */
	double Fraction = 0.0;
	/** World-space surface point where the trace ends [cm]: below End when clear, on the boundary when blocked. */
	FVector Location = FVector::ZeroVector;
	/**
	 * Horizontal world-space normal of the boundary edge, pointing back toward the start. Zero when clear, and also when
	 * blocked if Detour cannot name the edge (the trace passes exactly through a polygon corner).
	 */
	FVector HitNormal = FVector::ZeroVector;
	/** Polygon the trace started on. */
	FCustomNavPolygonRef StartPolygon;
	/** Last polygon the trace reached; it holds Location. */
	FCustomNavPolygonRef EndPolygon;
};
