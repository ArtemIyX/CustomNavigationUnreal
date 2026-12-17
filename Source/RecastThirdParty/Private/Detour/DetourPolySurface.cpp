#include "DetourPolySurface.h"
#include "DetourCommon.h"
#include <array>
#include <cfloat>
#include <cmath>

CUSTOMNAV_RECAST_BEGIN

struct dtPolySurface::Search
{
	using Point = std::array<double, 3>;
	static constexpr int TriangleVertices = 3;
	// Each of the six planes can add at most one vertex to the convex triangle.
	static constexpr int MaxVertices = TriangleVertices + 6;

	struct Triangle
	{
		Point vertices[TriangleVertices];
		Point normal;
		int axis;

		bool contains(const Point& point) const;
		bool snapToPlane(Point& point) const;
	};

	Point center;
	Point bmin;
	Point bmax;
	Point point;
	double distance = DBL_MAX;
	bool clipped = false;
	bool roundToFloat = true;

	bool contains(const Point& candidate) const;
	void consider(const Point& candidate, const Triangle& triangle);
	void considerPolygon(const Point* vertices, int count, const Triangle& triangle);
	void considerTriangle(const float* const* triangle);
	static int clip(const Point* input, int count, Point* output, int axis, double bound, bool lower);
	static Point subtract(const Point& a, const Point& b);
	static double dot(const Point& a, const Point& b);
	static Point cross(const Point& a, const Point& b);
	static Point lerp(const Point& a, const Point& b, double t);
};

bool dtPolySurface::containsPointXZ(const dtMeshTile& tile, const dtPoly& poly, const float* point)
{
	const double exact[]{point[0], point[1], point[2]};
	return containsPointXZ(tile, poly, exact);
}

bool dtPolySurface::containsPointXZ(const dtMeshTile& tile, const dtPoly& poly, const double* point)
{
	bool inside = false;
	for (int i = 0, prev = poly.vertCount - 1; i < poly.vertCount; prev = i++)
	{
		const float* a = &tile.verts[poly.verts[prev] * 3];
		const float* b = &tile.verts[poly.verts[i] * 3];
		const double edgeX = static_cast<double>(b[0]) - a[0];
		const double edgeZ = static_cast<double>(b[2]) - a[2];
		const double pointX = static_cast<double>(point[0]) - a[0];
		const double pointZ = static_cast<double>(point[2]) - a[2];
		const double side = edgeX * pointZ - edgeZ * pointX;
		if (side == 0.0 && point[0] >= dtMin(a[0], b[0]) && point[0] <= dtMax(a[0], b[0])
			&& point[2] >= dtMin(a[2], b[2]) && point[2] <= dtMax(a[2], b[2]))
		{
			return true;
		}
		if ((a[2] > point[2]) != (b[2] > point[2]) && (side > 0.0) == (edgeZ > 0.0))
		{
			inside = !inside;
		}
	}
	return inside;
}

bool dtPolySurface::passesEdgeTestsXZ(const dtMeshTile& tile, const dtPoly& poly, const float* point)
{
	// Same expressions as dtIntersectSegmentPoly2D, so the result matches its rounding.
	for (int i = 0, prev = poly.vertCount - 1; i < poly.vertCount; prev = i++)
	{
		const float* a = &tile.verts[poly.verts[prev] * 3];
		const float* b = &tile.verts[poly.verts[i] * 3];
		float edge[3];
		float diff[3];
		dtVsub(edge, b, a);
		dtVsub(diff, point, a);
		if (dtVperp2D(edge, diff) < 0.0f)
		{
			return false;
		}
	}
	return true;
}

double dtPolySurface::distanceSquared(const float* a, const float* b)
{
	const double dx = static_cast<double>(a[0]) - b[0];
	const double dy = static_cast<double>(a[1]) - b[1];
	const double dz = static_cast<double>(a[2]) - b[2];
	return dx * dx + dy * dy + dz * dz;
}

dtPolySurface::Search::Point dtPolySurface::Search::subtract(const Point& a, const Point& b)
{
	return {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
}

double dtPolySurface::Search::dot(const Point& a, const Point& b)
{
	return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

dtPolySurface::Search::Point dtPolySurface::Search::cross(const Point& a, const Point& b)
{
	return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}

dtPolySurface::Search::Point dtPolySurface::Search::lerp(const Point& a, const Point& b, const double t)
{
	return {a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t};
}

bool dtPolySurface::Search::Triangle::contains(const Point& point) const
{
	const int u = (axis + 1) % 3;
	const int v = (u + 1) % 3;
	for (int i = 0, prev = TriangleVertices - 1; i < TriangleVertices; prev = i++)
	{
		const Point edge = subtract(vertices[i], vertices[prev]);
		const Point delta = subtract(point, vertices[prev]);
		const double side = edge[u] * delta[v] - edge[v] * delta[u];
		if ((normal[axis] > 0.0 && side < 0.0) || (normal[axis] < 0.0 && side > 0.0))
		{
			return false;
		}
	}
	return true;
}

bool dtPolySurface::Search::Triangle::snapToPlane(Point& point) const
{
	if (!contains(point))
	{
		return false;
	}
	if (normal[axis] != 0.0)
	{
		const int u = (axis + 1) % 3;
		const int v = (u + 1) % 3;
		const Point delta = subtract(point, vertices[0]);
		point[axis] =
			static_cast<float>(vertices[0][axis] - (normal[u] * delta[u] + normal[v] * delta[v]) / normal[axis]);
	}
	return true;
}

bool dtPolySurface::Search::contains(const Point& candidate) const
{
	for (int axis = 0; axis < 3; ++axis)
	{
		if (!(candidate[axis] >= bmin[axis] && candidate[axis] <= bmax[axis]))
		{
			return false;
		}
	}
	return true;
}

void dtPolySurface::Search::consider(const Point& candidate, const Triangle& triangle)
{
	Point selected = candidate;
	if (clipped && roundToFloat)
	{
		selected = {
			static_cast<float>(candidate[0]), static_cast<float>(candidate[1]), static_cast<float>(candidate[2])};
		if (!triangle.snapToPlane(selected) || !contains(selected))
		{
			// Rounding an edge point can cross the edge. Recompute the dependent coordinate
			// for neighboring representable points rather than clamping it away from the surface.
			const int u = (triangle.axis + 1) % 3;
			const int v = (u + 1) % 3;
			const float roundedU = static_cast<float>(selected[u]);
			const float roundedV = static_cast<float>(selected[v]);
			const float adjacentU[] = {std::nextafter(roundedU, -FLT_MAX), roundedU, std::nextafter(roundedU, FLT_MAX)};
			const float adjacentV[] = {std::nextafter(roundedV, -FLT_MAX), roundedV, std::nextafter(roundedV, FLT_MAX)};
			double bestDistance = DBL_MAX;
			for (const float newU : adjacentU)
			{
				for (const float newV : adjacentV)
				{
					Point nearby = selected;
					nearby[u] = newU;
					nearby[v] = newV;
					if (triangle.snapToPlane(nearby) && contains(nearby))
					{
						const Point delta = subtract(nearby, center);
						const double candidateDistance = dot(delta, delta);
						if (candidateDistance < bestDistance)
						{
							bestDistance = candidateDistance;
							selected = nearby;
						}
					}
				}
			}
			if (bestDistance == DBL_MAX)
			{
				return;
			}
		}
	}

	if (clipped && !contains(selected))
	{
		return;
	}
	const Point delta = subtract(selected, center);
	const double candidateDistance = dot(delta, delta);
	if (candidateDistance < distance)
	{
		distance = candidateDistance;
		point = selected;
	}
}

void dtPolySurface::Search::considerPolygon(const Point* vertices, const int count, const Triangle& triangle)
{
	for (int i = 0, prev = count - 1; i < count; prev = i++)
	{
		const Point& a = vertices[prev];
		const Point& b = vertices[i];
		const Point edge = subtract(b, a);
		const double lengthSquared = dot(edge, edge);
		const double t = lengthSquared > 0.0 ? dtClamp(dot(subtract(center, a), edge) / lengthSquared, 0.0, 1.0) : 0.0;
		consider(lerp(a, b, t), triangle);
	}

	const double normalLengthSquared = dot(triangle.normal, triangle.normal);
	if (normalLengthSquared > 0.0)
	{
		const double t = dot(subtract(center, triangle.vertices[0]), triangle.normal) / normalLengthSquared;
		const Point foot = {
			center[0] - triangle.normal[0] * t, center[1] - triangle.normal[1] * t, center[2] - triangle.normal[2] * t};
		if (triangle.contains(foot) && (!clipped || contains(foot)))
		{
			consider(foot, triangle);
		}
	}
}

int dtPolySurface::Search::clip(
	const Point* input, const int count, Point* output, const int axis, const double bound, const bool lower)
{
	int written = 0;
	for (int i = 0, prev = count - 1; i < count; prev = i++)
	{
		const double previous = input[prev][axis];
		const double current = input[i][axis];
		if ((previous < bound && current > bound) || (previous > bound && current < bound))
		{
			const double t = (bound - previous) / (current - previous);
			output[written] = lerp(input[prev], input[i], t);
			output[written][axis] = bound;
			++written;
		}
		if (lower ? current >= bound : current <= bound)
		{
			output[written++] = input[i];
		}
	}
	return written;
}

void dtPolySurface::Search::considerTriangle(const float* const* input)
{
	Triangle triangle{};
	Point buffers[2][MaxVertices];
	for (int i = 0; i < TriangleVertices; ++i)
	{
		triangle.vertices[i] = {input[i][0], input[i][1], input[i][2]};
		buffers[0][i] = triangle.vertices[i];
	}
	triangle.normal = cross(
		subtract(triangle.vertices[1], triangle.vertices[0]), subtract(triangle.vertices[2], triangle.vertices[0]));
	for (int axis = 1; axis < 3; ++axis)
	{
		if (std::abs(triangle.normal[axis]) > std::abs(triangle.normal[triangle.axis]))
		{
			triangle.axis = axis;
		}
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
	if (count > 0)
	{
		considerPolygon(buffers[0], count, triangle);
	}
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
	if (closest)
	{
		for (int axis = 0; axis < 3; ++axis)
		{
			closest[axis] = static_cast<float>(search.point[axis]);
		}
	}
	return true;
}

bool dtPolySurface::closestPoint(const dtMeshTile& tile, const dtPoly& poly, const float* center, float* closest)
{
	Search search{};
	search.center = {center[0], center[1], center[2]};
	return searchPoly(tile, poly, search, closest);
}

bool dtPolySurface::closestPointInBox(
	const dtMeshTile& tile, const dtPoly& poly, const double* center, const double* halfExtents, float* closest)
{
	Search search{};
	search.clipped = true;
	for (int axis = 0; axis < 3; ++axis)
	{
		search.center[axis] = center[axis];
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
	return searchPoly(tile, poly, search, closest);
}

bool dtPolySurface::closestPointInBoxExact(
	const dtMeshTile& tile, const dtPoly& poly, const double* center, const double* halfExtents, double* closest)
{
	Search search{};
	search.clipped = true;
	search.roundToFloat = false;
	for (int axis = 0; axis < 3; ++axis)
	{
		search.center[axis] = center[axis];
		search.bmin[axis] = center[axis] - halfExtents[axis];
		search.bmax[axis] = center[axis] + halfExtents[axis];
	}
	if (!searchPoly(tile, poly, search, nullptr))
	{
		return false;
	}
	for (int axis = 0; axis < 3; ++axis)
	{
		closest[axis] = search.point[axis];
	}
	return true;
}

CUSTOMNAV_RECAST_END
