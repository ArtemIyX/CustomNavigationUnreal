#pragma once

#include "DetourNavMesh.h"

CUSTOMNAV_RECAST_BEGIN

/// Closest-point tests on the triangulated ground surface of a Detour polygon.
class dtPolySurface
{
public:
	static bool closestPoint(const dtMeshTile& tile, const dtPoly& poly, const float* center, float* closest);
	static bool closestPointInBox(
		const dtMeshTile& tile, const dtPoly& poly, const double* center, const double* halfExtents, float* closest);
	static bool closestPointInBoxExact(
		const dtMeshTile& tile, const dtPoly& poly, const double* center, const double* halfExtents, double* closest);
	static bool containsPointXZ(const dtMeshTile& tile, const dtPoly& poly, const float* point);
	static bool containsPointXZ(const dtMeshTile& tile, const dtPoly& poly, const double* point);
	/// The float edge test raycast applies to its start polygon: true when no edge has the point on its outer side.
	static bool passesEdgeTestsXZ(const dtMeshTile& tile, const dtPoly& poly, const float* point);
	static double distanceSquared(const float* a, const float* b);

private:
	struct Search;
	static bool searchPoly(const dtMeshTile& tile, const dtPoly& poly, Search& search, float* closest);
};

CUSTOMNAV_RECAST_END
