# Recast Navigation

- Upstream: https://github.com/recastnavigation/recastnavigation
- Intended reference release: [v1.6.0](https://github.com/recastnavigation/recastnavigation/releases/tag/v1.6.0)
- Release commit: `6dc1667f580357e8a2154c28b7867bea7e8ad3a7`
- Included components: Recast and Detour. DetourCrowd, DetourTileCache, DebugUtils and RecastDemo are not included.
- License: see `License.txt` in this directory and the notices in the source files.

For calling Recast and Detour from plugin code (pipeline, signatures, units, Detour setup) see [RECAST_API.md](RECAST_API.md). For the plugin API see the [plugin README](../../README.md).

## Source provenance and local changes

The intended reference is v1.6.0, but the current files are **not an exact copy of that release**. A comparison against the release found differences beyond Unreal integration, including changes in Recast area processing and Detour navigation code. The exact origin of those differences has not been established; do not treat the release commit as a verified pin for the current source.

The headers add `RECASTTHIRDPARTY_API` annotations to expose declarations through the Unreal module. Every header and source file is wrapped in `namespace CustomNavRecast` (macros `CUSTOMNAV_RECAST_BEGIN` / `CUSTOMNAV_RECAST_END` from `Public/RecastThirdPartyNamespace.h`), with includes moved above the namespace; the placement `operator new` / `operator delete` in `RecastAlloc.h` stay global and take `CustomNavRecast::rcNewTag`. This keeps the symbols apart from the engine's `Navmesh` copy in monolithic builds. Reapply it after an update. Source files also have changes such as include ordering. The altered files have not yet been fully audited or individually marked; compare them against the reference before replacing or redistributing them, and preserve the upstream copyright and license notices.

Changes to how Detour links neighbouring tiles, marked with `CustomNavigation:` comments in the source (reapply them after an update; `CustomNavigation.Tiles.Seam*` and `CustomNavigation.Workflow.Detour.LinkPool` cover them):

- `dtNavMesh::findConnectingPolys` is resumable and `connectExtLinks` calls it until the neighbour has no polygons left. Upstream stops at four neighbours per edge.
- `dtCreateNavMeshData` reserves one link per cell of a portal edge, at least two. Upstream reserves two per edge.
- `dtNavMesh::addTile` returns `DT_SUCCESS | DT_BUFFER_TOO_SMALL` when links are missing because a tile ran out of them. Upstream drops them silently.
- `getPortalClimb` caps the height tolerance between two portals at half the agent height, but never below the climb itself. Upstream always accepts twice the climb, which can join two storeys.

Additions to the Detour query API for the spatial queries of `FCustomNavRuntime`, also marked with `CustomNavigation:` comments (`CustomNavigation.Runtime.Projection.*`, `.Raycast.*` and `.Reachability.*` cover them):

- `dtQueryFilter` has an exclude-area mask (`setExcludeAreas`, `getExcludeAreas`), one bit per area id, and `passFilter` rejects a polygon whose area bit is set. Upstream filters only by polygon flags.
- `dtNavMeshQuery::findPolysWithinCost` is a Dijkstra search like `findPolysAroundCircle`, bounded by a total cost instead of a circle. It takes its outputs and limits in `dtCostSearchResult`, returns polygons in order of cost, each with its final cost and entry point, and reports `DT_OUT_OF_NODES` or `DT_BUFFER_TOO_SMALL` when its node cap or the output ran out before every polygon within the budget was returned.
- `dtNavMeshQuery::closestPointInsidePoly` is `closestPointOnPoly` moved, when needed, just inside the polygon so that `raycast` accepts it as a start. Upstream `raycast` gives up on a start that rounding left outside an edge.

The module is a regular Unreal runtime module. UBT compiles the implementation files under `Private/Recast` and `Private/Detour`; no separate CMake build is required. Unity builds are disabled for this module. `NavigationTests` contains the `CustomNavigation.API` editor automation smoke test.

## Updating

1. Check out the desired upstream release or commit and record its full commit hash and URL.
2. Compare the existing Recast and Detour files with both the current reference and the new revision. Identify and document all local differences before deciding which to retain.
3. Replace the included headers and implementation files, preserving upstream notices and the license. Reapply necessary Unreal integration changes and clearly mark altered upstream files.
4. Update this document with the verified revision, included components and complete local modification inventory.
5. Build the available Unreal Editor target with UBT and run `CustomNavigation.API`. Verify coexistence with Unreal's navigation modules and record the engine version, commands, results and tested platforms.
