#include "DetourPolySurface.h"
#include "DetourCommon.h"
#include <cfloat>
#include <cmath>

CUSTOMNAV_RECAST_BEGIN

struct dtPolySurface::Search
{
	using Point = float[3];
	static constexpr int TriangleVertices = 3;
	// Each of the six planes can add at most one vertex to the convex triangle.
	static constexpr int MaxVertices = TriangleVertices + 6;

	Point center;
	Point bmin;
	Point bmax;
	Point point;
	double distance = DBL_MAX;
	bool clipped = false;

	void consider(const float* candidate);
	void considerPolygon(const Point* vertices, int count);
	void considerTriangle(const float* const* triangle);
	static int clip(const Point* input, int count, Point* output, int axis, float bound, bool lower);
};

double dtPolySurface::distanceSquared(const float* a, const float* b)
{
	const double dx = static_cast<double>(a[0]) - b[0];
	const double dy = static_cast<double>(a[1]) - b[1];
	const double dz = static_cast<double>(a[2]) - b[2];
	return dx * dx + dy * dy + dz * dz;
}

void dtPolySurface::Search::consider(const float* candidate)
{
	const double candidateDistance = dtPolySurface::distanceSquared(candidate, center);
	if (candidateDistance < distance)
	{
		distance = candidateDistance;
		dtVcopy(point, candidate);
	}
}

void dtPolySurface::Search::considerPolygon(const Point* vertices, const int count)
{
	for (int i = 0, prev = count - 1; i < count; prev = i++)
	{
		const float* a = vertices[prev];
		const float* b = vertices[i];
		const double edgeLength = dtPolySurface::distanceSquared(a, b);
		double dot = 0.0;
		for (int axis = 0; axis < 3; ++axis)
		{
			dot += (static_cast<double>(center[axis]) - a[axis]) * (static_cast<double>(b[axis]) - a[axis]);
		}
		const float t = edgeLength > 0.0 ? static_cast<float>(dtClamp(dot / edgeLength, 0.0, 1.0)) : 0.0f;
		Point candidate;
		dtVlerp(candidate, a, b, t);
		consider(candidate);
	}

	for (int i = 1; i + 1 < count; ++i)
	{
		Point ab, ac, normal;
		dtVsub(ab, vertices[i], vertices[0]);
		dtVsub(ac, vertices[i + 1], vertices[0]);
		dtVcross(normal, ab, ac);
		if (dtVdot(normal, normal) > 0.0f)
		{
			Point candidate;
			dtClosestPtPointTriangle(candidate, center, vertices[0], vertices[i], vertices[i + 1]);
			consider(candidate);
		}
	}
}

int dtPolySurface::Search::clip(
	const Point* input, const int count, Point* output, const int axis, const float bound, const bool lower)
{
	int written = 0;
	for (int i = 0, prev = count - 1; i < count; prev = i++)
	{
		const double previous = input[prev][axis];
		const double current = input[i][axis];
		if ((previous < bound && current > bound) || (previous > bound && current < bound))
		{
			const float t = static_cast<float>((bound - previous) / (current - previous));
			dtVlerp(output[written], input[prev], input[i], t);
			output[written][axis] = bound;
			++written;
		}
		if (lower ? current >= bound : current <= bound)
		{
			dtVcopy(output[written++], input[i]);
		}
	}
	return written;
}

void dtPolySurface::Search::considerTriangle(const float* const* triangle)
{
	Point buffers[2][MaxVertices];
	for (int i = 0; i < TriangleVertices; ++i)
	{
		dtVcopy(buffers[0][i], triangle[i]);
	}
	int count = TriangleVertices;
	if (clipped)
	{
		for (int axis = 0; axis < 3 && count > 0; ++axis)
		{
			count = clip(buffers[0], count, buffers[1], axis, bmin[axis], true);
			count = clip(buffers[1], count, buffers[0], axis, bmax[axis], false);
		}
	}
	considerPolygon(buffers[0], count);
}

bool dtPolySurface::searchPoly(const dtMeshTile& tile, const dtPoly& poly, Search& search, float* closest)
{
	if (poly.getType() != DT_POLYTYPE_GROUND)
	{
		return false;
	}
	const dtPolyDetail& detail = tile.detailMeshes[&poly - tile.polys];
	for (int i = 0; i < detail.triCount; ++i)
	{
		const unsigned char* indices = &tile.detailTris[(detail.triBase + i) * 4];
		const float* triangle[3];
		for (int vertex = 0; vertex < Search::TriangleVertices; ++vertex)
		{
			const int index = indices[vertex];
			triangle[vertex] = index < poly.vertCount
								 ? &tile.verts[poly.verts[index] * 3]
								 : &tile.detailVerts[(detail.vertBase + index - poly.vertCount) * 3];
		}
		search.considerTriangle(triangle);
	}
	if (search.distance == DBL_MAX)
	{
		return false;
	}
	dtVcopy(closest, search.point);
	return true;
}

bool dtPolySurface::closestPoint(const dtMeshTile& tile, const dtPoly& poly, const float* center, float* closest)
{
	Search search{};
	dtVcopy(search.center, center);
	return searchPoly(tile, poly, search, closest);
}

bool dtPolySurface::closestPointInBox(
	const dtMeshTile& tile, const dtPoly& poly, const double* center, const double* halfExtents, float* closest)
{
	Search search{};
	search.clipped = true;
	for (int axis = 0; axis < 3; ++axis)
	{
		search.center[axis] = static_cast<float>(center[axis]);
		const double min = dtMax(center[axis] - halfExtents[axis], static_cast<double>(-FLT_MAX));
		const double max = dtMin(center[axis] + halfExtents[axis], static_cast<double>(FLT_MAX));
		float lower = static_cast<float>(min);
		float upper = static_cast<float>(max);
		// Inward rounding keeps the float result representable inside the caller's double-precision box.
		if (lower < min)
		{
			lower = std::nextafter(lower, FLT_MAX);
		}
		if (upper > max)
		{
			upper = std::nextafter(upper, -FLT_MAX);
		}
		if (lower > upper)
		{
			return false;
		}
		search.bmin[axis] = lower;
		search.bmax[axis] = upper;
	}
	if (!searchPoly(tile, poly, search, closest))
	{
		return false;
	}
	for (int axis = 0; axis < 3; ++axis)
	{
		closest[axis] = dtClamp(closest[axis], search.bmin[axis], search.bmax[axis]);
	}
	return true;
}

CUSTOMNAV_RECAST_END
