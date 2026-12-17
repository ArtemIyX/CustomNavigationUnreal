# Recast and Detour API reference (vendored copy)

A working reference for code in this plugin that calls Recast or Detour directly. The signatures below are taken from the headers in `Public/Recast` and `Public/Detour` of **this** copy, which differs from upstream v1.6.0 in places (see `README.md`). When in doubt, read the header.

## Including

```cpp
// Build.cs: PrivateDependencyModuleNames.Add("RecastThirdParty");
THIRD_PARTY_INCLUDES_START
#include "Recast/Recast.h"
#include "Detour/DetourNavMesh.h"
#include "Detour/DetourNavMeshBuilder.h"
#include "Detour/DetourNavMeshQuery.h"
THIRD_PARTY_INCLUDES_END

using namespace CustomNavRecast; // or qualify: CustomNavRecast::rcContext
```

- Everything vendored is in `namespace CustomNavRecast`, so it does not clash with the engine's own Recast in monolithic builds.

- Do **not** call `rcAllocSetCustom` or `dtAllocSetCustom`, and do not replace the global log. They are process-wide and affect every user.
- Use a per-build `rcContext` subclass for logging instead (override `doLog`; timers are optional).
- The engine has its own Recast copy inside the `Navmesh` module (global namespace). Never include both in one translation unit: the header guards collide.

## Conventions

- **Space**: right-handed, **Y up**. Positions are `float[3]` = `{x, y, z}`; the ground plane is XZ. Grid "width" is X and "height/depth" is Z.
- **Winding**: a triangle faces up when its normal `cross(v1 - v0, v2 - v0)` has `y > 0`, which `rcClearUnwalkableTriangles` and `rcMarkWalkableTriangles` compute. With Y up this is counter-clockwise seen from above. Do not assume a winding for `rcPolyMesh` polygons: compute the signed area and normalize, as `CustomNavigationRecastBuilder.cpp` does.
- **Units**:

  | Unit | Meaning | Used for |
  |---|---|---|
  | wu | World units | Bounds, vertex positions, `cs`, `ch`, `detailSampleDist`, `detailSampleMaxError` |
  | vx | Voxels | `walkableHeight` and `walkableClimb` (in `ch`), `walkableRadius`, `maxEdgeLen` and `borderSize` (in `cs`) |

  `maxSimplificationError` is in cells; `minRegionArea` and `mergeRegionArea` are in cells (area).
- **Area ids**: `RC_NULL_AREA = 0` (not walkable), `RC_WALKABLE_AREA = 63`. Values 1..63 are user areas. Detour uses the same ids (`dtPoly::getArea`, at most 63).
- **Integer limits**:
  - `RC_SPAN_MAX_HEIGHT = 8191`: grid height in cells must stay below it.
  - `rcPolyMesh` indices are `unsigned short`; `RC_MESH_NULL_IDX = 0xffff` marks an unused polygon vertex.
  - At most 65 535 vertices per poly mesh.
  - `nvp` (verts per polygon) ≤ `DT_VERTS_PER_POLYGON = 6`.
  - Grid columns are indexed as `int` (`x + y*w`): `w*h` must not exceed `INT_MAX`.
  - `rcCompactCell` packs the first span index into 24 bits and the span count into 8 bits: at most 16 777 216 walkable spans per compact heightfield. `rcBuildCompactHeightfield` does not check this.
  - `rcCompactSpan::h` (free space above the span) is clamped to 255, so with `walkableHeight` above 255 no span connects to a neighbour.
  - Neighbour links store the layer index in 6 bits and `RC_NOT_CONNECTED = 0x3f`: at most 63 walkable spans per column can be linked. More only logs "too many layers", and 256 or more wrap the 8-bit span count.
  - `rcErodeWalkableArea` stores distances doubled in a byte: `walkableRadius` ≤ 127.
  - Region ids are `unsigned short`, and ids with `RC_BORDER_REG = 0x8000` set mean tile border: `rcBuildContours` skips them. `rcBuildRegions` only fails at id 0xFFFF, so with `borderSize = 0` regions past 32 767 are silently missing from the mesh.

## Recast build pipeline

Each step lists its call, the Recast objects it reads and writes, and notes:

1. **Grid size**:
   - Call: `rcCalcGridSize(const float* bmin, const float* bmax, float cs, int* w, int* h)`.
   - Gives `w = (int)((bmax[0]-bmin[0])/cs + 0.5f)`, and likewise for `h`.
2. **Heightfield**:
   - Call: `rcAllocHeightfield()`, then `rcCreateHeightfield(ctx, hf, w, h, bmin, bmax, cs, ch)`.
   - Free with `rcFreeHeightField` (capital F).
3. **Triangle areas**:
   - Call: `rcClearUnwalkableTriangles(ctx, slopeDeg, verts, nv, tris, nt, areas)`.
   - Reads the `areas` input; writes `areas`.
   - Sets steep triangles to `RC_NULL_AREA` and keeps the others' ids. `rcMarkWalkableTriangles` instead sets flat triangles to `RC_WALKABLE_AREA`.
4. **Rasterize**:
   - Call: `rcRasterizeTriangles(ctx, verts, nv, tris, areas, nt, hf, flagMergeThr)`.
   - Writes `hf` spans.
   - Overloads exist for `int` indices, `unsigned short` indices, or no indices (`verts` holds `nt*3` vertices).
   - `flagMergeThr` is usually `walkableClimb`.
   - Returns false on allocation failure.
5. **Filter**:
   - Calls: `rcFilterLowHangingWalkableObstacles(ctx, walkableClimb, hf)`, `rcFilterLedgeSpans(ctx, walkableHeight, walkableClimb, hf)`, `rcFilterWalkableLowHeightSpans(ctx, walkableHeight, hf)`.
   - Edit `hf` in place.
   - Each one is optional.
6. **Compact**:
   - Call: `rcAllocCompactHeightfield()`, then `rcBuildCompactHeightfield(ctx, walkableHeight, walkableClimb, hf, chf)`.
   - Reads `hf`; writes `chf`.
   - `chf.spanCount == 0` means nothing walkable. The heightfield may be freed after this.
7. **Erode**:
   - Call: `rcErodeWalkableArea(ctx, walkableRadius, chf)`.
   - Edits `chf` areas.
   - Skip it when the radius is 0.
8. **Mark areas** (optional):
   - Calls: `rcMarkBoxArea`, `rcMarkConvexPolyArea(ctx, verts, nverts, minY, maxY, area, chf)`, `rcMarkCylinderArea`.
   - Edit `chf` areas.
9. **Partition**, one of:
   - Watershed: `rcBuildDistanceField(ctx, chf)`, then `rcBuildRegions(ctx, chf, borderSize, minArea, mergeArea)`. Best quality and slowest.
   - Monotone: `rcBuildRegionsMonotone(ctx, chf, borderSize, minArea, mergeArea)`. Fast, but gives long thin polygons.
   - Layers: `rcBuildLayerRegions(ctx, chf, borderSize, minArea)`.

   Writes `chf` regions. `borderSize` is 0 for a single tile and `walkableRadius + 3` for tiles.
10. **Contours**:
    - Call: `rcAllocContourSet()`, then `rcBuildContours(ctx, chf, maxError, maxEdgeLen, cset, RC_CONTOUR_TESS_WALL_EDGES)`.
    - Reads `chf`; writes `cset`.
    - `cset.nconts == 0` means no regions.
11. **Poly mesh**:
    - Call: `rcAllocPolyMesh()`, then `rcBuildPolyMesh(ctx, cset, nvp, pmesh)`.
    - Reads `cset`; writes `pmesh`.
12. **Detail mesh**:
    - Call: `rcAllocPolyMeshDetail()`, then `rcBuildPolyMeshDetail(ctx, pmesh, chf, sampleDist, sampleMaxError, dmesh)`.
    - Reads `pmesh` and `chf`; writes `dmesh`.
    - `sampleDist < 0.9*cs` disables sampling.

Each `rcAlloc*` has a matching `rcFree*`. They return `nullptr` on out-of-memory. Every `rcBuild*` returns `false` on failure and logs through `ctx`. Use RAII in Unreal code (see `TRecastPtr` in `CustomNavigationRecastBuilder.cpp`).

### Key structures

`rcPolyMesh`:
- `verts`: `unsigned short[nverts*3]`, grid coordinates. World position is `bmin + (v[0]*cs, v[1]*ch, v[2]*cs)`.
- `polys`: `unsigned short[npolys*2*nvp]`. The first `nvp` entries are vertex indices, padded with `RC_MESH_NULL_IDX`. The next `nvp` entries are neighbours: a polygon index, `RC_MESH_NULL_IDX` for a wall, or the `0x8000` bit for a tile border.
- `regs`, `flags` (`unsigned short`) and `areas` (`unsigned char`), one per polygon.
- Also: `nvp`, `bmin`, `bmax`, `cs`, `ch`, `borderSize`, `maxEdgeError`.

`rcPolyMeshDetail`:
- `meshes`: `unsigned int[nmeshes*4]`, one entry per polygon: `{vertBase, vertCount, triBase, triCount}`.
- `verts`: `float[nverts*3]`, world units, absolute.
- `tris`: `unsigned char[ntris*4]`. The first three entries are indices **relative to that polygon's `vertBase`**; the fourth holds edge flags.

`rcCompactHeightfield`:
- `width`, `height`, `spanCount`, `walkableHeight`, `walkableClimb`, `borderSize`, `maxRegions`.
- Arrays: `cells`, `spans`, `dist`, `areas`.

`rcConfig`: a plain struct holding all the parameters above. It is optional; the functions take the values directly.

## Detour (runtime navmesh and queries)

`CustomNavigationUnreal` builds one single-tile navmesh per region on the worker (`FCustomNavDetourMeshBuilder`) and searches it on the game thread (`FCustomNavPathQuery`, behind `UCustomNavigationWorldSubsystem::FindPath`). Endpoint projection uses the vendored `findNearestPolyInTile` entry point to traverse the published tile's BV tree directly. It clips candidate surface triangles to the requested box when their ordinary projection is outside it. The plugin uses `findPathToClosestReachable` to choose the closest reachable surface point after a completed search with an unreachable goal. Tile creation accepts up to `DT_MAX_TILE_POLYS` ground polygons because one-based internal links reserve their high bit. Tiled regions are described in [Tiled navmesh](#tiled-navmesh) below. Typical single-tile setup:

```cpp
// 1. Fill the create params from rcPolyMesh + rcPolyMeshDetail (vertices in Recast space).
dtNavMeshCreateParams P = {};
P.verts = pmesh.verts; P.vertCount = pmesh.nverts;
P.polys = pmesh.polys; P.polyAreas = pmesh.areas; P.polyFlags = flags /* non-zero, else polys are filtered out */;
P.polyCount = pmesh.npolys; P.nvp = pmesh.nvp;
P.detailMeshes = dmesh.meshes; P.detailVerts = dmesh.verts; P.detailVertsCount = dmesh.nverts;
P.detailTris = dmesh.tris; P.detailTriCount = dmesh.ntris;
P.walkableHeight = AgentHeightWu; P.walkableRadius = AgentRadiusWu; P.walkableClimb = AgentClimbWu; // world units here
rcVcopy(P.bmin, pmesh.bmin); rcVcopy(P.bmax, pmesh.bmax);
P.cs = cs; P.ch = ch; P.buildBvTree = true;

unsigned char* Data = nullptr; int DataSize = 0;
dtCreateNavMeshData(&P, &Data, &DataSize);                    // false on bad input

// 2. Navmesh owns Data with DT_TILE_FREE_DATA.
dtNavMesh* Nav = dtAllocNavMesh();
Nav->init(Data, DataSize, DT_TILE_FREE_DATA);                 // single-tile; tiled: init(const dtNavMeshParams*) + addTile(...)

// 3. Query.
dtNavMeshQuery* Q = dtAllocNavMeshQuery();
Q->init(Nav, 2048 /*maxNodes*/);
dtQueryFilter Filter;                                         // include/exclude flags, per-area costs
dtPolyRef StartRef; float StartPt[3];
Q->findNearestPoly(StartPos, HalfExtents, &Filter, &StartRef, StartPt);
Q->findPath(StartRef, EndRef, StartPt, EndPt, &Filter, PathRefs, &PathCount, MaxPath);
Q->findStraightPath(StartPt, EndPt, PathRefs, PathCount, StraightPts, StraightFlags, StraightRefs, &StraightCount, MaxStraight);

dtFreeNavMeshQuery(Q); dtFreeNavMesh(Nav);
```

Other query calls (in `DetourNavMeshQuery.h`): `raycast`, `moveAlongSurface`, `findRandomPoint`, `closestPointOnPoly`, `getPolyHeight`, `findPolysAroundCircle` and `queryPolygons`.

- **Status**: every call returns `dtStatus`. Check it with `dtStatusSucceed(s)`, `dtStatusFailed(s)`, `dtStatusInProgress(s)` and `dtStatusDetail(s, DT_BUFFER_TOO_SMALL)`, among others.
- **Threading**: a `dtNavMesh` may be read concurrently, but each thread needs its own `dtNavMeshQuery`. Mutating tiles (`addTile` / `removeTile`) needs exclusive access.
- **Node pool reuse**: `dtNavMeshQuery::init` keeps the node pool of an earlier call when it is at least `maxNodes` large, so a reused query object can visit more nodes than the last `init` asked for. Allocate a new query to lower the limit, or use a search that takes its own cap, like `findPolysWithinCost`.

### Spatial queries

`FCustomNavSpatialQuery` serves the projection, raycast and reachability queries of `FCustomNavRuntime` with local additions to the query API, marked with `CustomNavigation:` comments:

- **Area mask.** `dtQueryFilter::setExcludeAreas(Mask)` excludes every area whose bit is set (bit `i` for area id `i`), and `passFilter` checks it next to the polygon flags. The plugin keeps the include flags at its walkable flag and builds the mask from `FCustomNavAreaFilter`.
- **Projection.** `findNearestPolyPrecise`, as for path endpoints (see [Tiled navmesh](#tiled-navmesh)).
- **Raycast start.** `closestPointInsidePoly(Ref, Pos, Closest)` is `closestPointOnPoly` with one more guarantee: the point passes the float edge tests that `raycast` applies to its start polygon. A point on an edge, interpolated in float, can lie just outside it, and `raycast` then returns success with no visited polygon. The plugin starts every raycast from this point.
- **Reachability.** `findPolysWithinCost(StartRef, StartPos, MaxCost, &Filter, &Result)` is a Dijkstra search bounded by total cost. `dtCostSearchResult` holds the optional output arrays (`resultRef`, `resultCost`, `resultPos`), their capacity `maxResult`, the cap `maxNodes` on polygons the search may hold, and the `resultCount` it found. Polygons come in order of cost, each with its final cost. When the cap or the output runs out first, the status carries `DT_OUT_OF_NODES` or `DT_BUFFER_TOO_SMALL` and the polygons returned so far stay valid. `maxNodes` must not exceed the node pool, so a larger pool from an earlier query can be kept.

### Tiled navmesh

With `FCustomNavBuildSettings::bBuildTiles` the plugin builds one Detour tile per grid cell of the region and installs them into one `dtNavMesh` on the game thread (`FCustomNavTileAssembler`). It follows the upstream tiled sample (`Sample_TileMesh`):

- **Shared frame.** Every tile's snapshot uses the region centre as its Recast origin. `dtNavMeshParams::orig` is the region's minimum corner in that frame, `tileWidth` and `tileHeight` are `TileSizeCells * cs`, and `maxTiles` / `maxPolys` split the 22 bits a 32-bit `dtPolyRef` leaves after the 10 salt bits (`FCustomNavTileGrid`). Unreal X and Y map to Recast X and Z and to Detour `tileX` and `tileY`; there is one layer per tile.
- **Border.** Each tile rasterizes its core plus `borderSize = ceil(AgentRadius / cs) + 3` cells on every horizontal side, and `rcBuildRegions` gets the same `borderSize` (contour tracing reads it back from the compact heightfield), so erosion and contours at a seam see the same cells on both sides. The polygon mesh then covers only the core, and `rcBuildPolyMesh` flags border edges with `DT_EXT_LINK` portals, which `dtCreateNavMeshData` keeps when `tileX` / `tileY` / `tileLayer` and `bmin` / `bmax` describe the core.
- **Blocked portals.** Recast marks border edges as portals by position alone, and Detour joins two of them when their heights differ by up to twice `walkableClimb`. `FCustomNavTilePortalFilter` therefore runs between `rcBuildPolyMesh` and `dtCreateNavMeshData`: it looks up the cells along each portal in the padded compact heightfield and turns the edge into a wall (`RC_MESH_NULL_IDX`) when `rcGetCon` connects none of them to a walkable span across the seam.
- **Installation.** `dtNavMesh::init(const dtNavMeshParams*)` and one `addTile(Data, Size, DT_TILE_FREE_DATA, 0, nullptr)` per non-empty tile, in grid order. `addTile` connects portals to the neighbours already installed, in both directions. Detour writes links into the data it installs, so the plugin installs a fresh copy of each tile's cached bytes and keeps the cache unchanged; a rejected `addTile` frees nothing that is still cached. `addTile` returns `DT_SUCCESS | DT_BUFFER_TOO_SMALL` (a local change) when the tile is installed but some links did not fit, which the plugin reports as `TileLinksMissing`.
- **Projection across tiles.** `findNearestPolyPrecise` (a local addition next to `findNearestPolyInTilePrecise`) runs the precise per-tile projection over every populated tile whose bounds overlap the search box and keeps the nearest hit, so an endpoint on a seam projects like any other.

## Unit conversion used by this plugin

Unreal cm, Z up, to Recast (see the plugin README):
- Position: `(X, Z, Y) - origin`.
- Triangle `(A, B, C)` becomes `(A, C, B)`.
- `walkableHeight = ceil(H/ch)`, `walkableClimb = floor(C/ch)`, `walkableRadius = ceil(R/cs)`, `maxEdgeLen = floor(L/cs)`.
- Check that `walkableHeight ≥ 3` and `ceil((bmax.y - bmin.y)/ch) ≤ 8191`.
