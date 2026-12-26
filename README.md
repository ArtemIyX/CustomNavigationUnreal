# CustomNavigationUnreal

Builds a Recast navmesh for a world-space volume from geometry supplied by **providers**, asynchronously, without touching Unreal's own navigation system. The result is an immutable, Unreal-space mesh (polygons, a detail mesh and a read-only Detour navmesh) that you can draw and search for paths.

Each region is built as one Detour tile, or, with `bBuildTiles`, as a grid of tiles that form one Detour navmesh and rebuild locally (see [Tiled regions](#tiled-regions)). Each path query searches one region (see [Path queries](#path-queries)). Geometry comes from registered providers. Ready-made providers turn registered `UBoxComponent`s (see [Box provider](#box-provider)) and the collision of registered `UStaticMeshComponent`s (see [Static mesh provider](#static-mesh-provider)) into navigation geometry.

There are two ways to use it. `UCustomNavigationWorldSubsystem` serves a `UWorld`: it collects from providers and publishes on the game thread. `FCustomNavRuntime` needs no world and no game thread: code that already owns immutable geometry submits it from any thread and polls the results (see [Data-only runtime](#data-only-runtime)).

| Module | Type | Contents |
|---|---|---|
| `CustomNavigationUnreal` | Runtime | Provider API, snapshot, Recast and Detour builder, path queries, `FCustomNavRuntime`, `UCustomNavigationWorldSubsystem`, debug actor and component |
| `RecastThirdParty` | Runtime | Vendored Recast + Detour (see [its README](Source/RecastThirdParty/README.md) and the [API reference](Source/RecastThirdParty/RECAST_API.md)) |
| `NavigationTests` | Editor | Automation tests (`CustomNavigation.*`) |

## Quick start: see a navmesh

1. Place **Custom Navigation Debug Actor** (`ACustomNavigationDebugActor`) in any level.
2. In an editor world it builds when the level is loaded (or the actor is placed or streamed in) and again after every move or property change (`bAutoRebuildInEditor`). While you drag, the previous mesh stays visible until the new one is published. In PIE or game it builds on `BeginPlay`. From code or Blueprint: `BuildNavigation()` and `ClearNavigation()`.
3. With `bUseHardcodedTestScene` set, the actor registers its own provider: a floor with three tall blocks (300 cm) and a low platform (80 cm, above the climb limit), centred on the actor. The blocks themselves are not drawn: only the navmesh is. The coloured fill is one colour per Recast region. White lines are polygon edges.
4. `LastBuildSummary` (Details panel) shows the outcome, polygon count, warnings and the first error.

Drawing uses `UCustomNavigationDebugComponent` (a `UDebugDrawComponent`). Like the engine navmesh, it follows the **Navigation** show flag: press `P` in an editor viewport (in PIE or game, use the `show Navigation` console command). Set `bAlwaysDraw` on the component to ignore the flag.

### Preview a path

1. Select the debug actor and, in the Details panel under **Custom Navigation | Path Preview**, click **Preview Path** (`PreviewPath()` from code or Blueprint).
2. The default `PathStart` and `PathGoal` (relative to the actor) lie on both sides of the test scene's first block, so the route goes around it. Drag their diamond widgets in the viewport to move them; the route is searched again after every move, every property change and every rebuild.
3. A complete route is drawn green and a partial one orange, with a sphere at every waypoint. Stars mark the requested endpoints, and dashed lines join them to the ends of the route: they show how far each endpoint was projected and where a partial route stops short of the goal. Without a route only the two stars are drawn, in red.
4. `LastPathStatus` and `LastPathSummary` (`status | revision N | W waypoints | L cm`) show the result of the last query. `PathProjectionExtent` sets how far around each endpoint the navmesh is searched.
5. Click **Clear Path Preview** to stop it. `ClearNavigation()` stops it too.

The route uses the same drawing as the navmesh, so it follows the Navigation show flag as well.

## Demo level

Open **`/CustomNavigationUnreal/Demo/L_CustomNavigationDemo`** (Content Browser → Plugins → CustomNavigationUnreal Content → Demo; enable *Show Plugin Content* in the view options). It has:

- seven `ACustomNavigationDemoBox` actors (folder *Boxes*): the floor, a straight wall, a pillar turned by 45° with a walkable top, a platform scaled ×3 along Y with a walkable top, a 30 cm step that agents can climb, a block turned by 30° and scaled 2 × 0.5, and a tilted box that shows a known limitation;
- one `ACustomNavigationDebugActor` (*CustomNavigation*) with `bUseHardcodedTestScene` off, every box in `BoxSourceActors` and `bAlwaysDraw` on the draw component, so the navmesh is visible in the editor and in game without the Navigation show flag.

Move, rotate, scale or resize a box (in the editor, in PIE or from code) and the navmesh rebuilds at the next poll (`BoxPollInterval`), after the scheduler's debounce and the build itself. In game the world settings use `GameModeBase`, so you fly its default pawn (WASD, mouse, E and Q) from a start point above the floor. `Scripts/create_demo_level.py` recreates the level (instructions at the top of the file).

## Concepts

- **Region**: one build volume plus one agent profile, identified by `FCustomNavRegionKey { RegionId, AgentProfile }`. It is not tied to an actor.
- **Provider** (`ICustomNavGeometryProvider`): code that copies geometry into a collector on request.
- **Snapshot**: an owned, immutable, validated copy of all collected geometry in Recast space. It is the worker's only input.
- **Published mesh** (`FCustomNavRegionMeshPtr` = `TSharedPtr<const FCustomNavRegionMesh, ThreadSafe>`): the result in Unreal world space. Anyone holding the pointer keeps it alive, even after a rebuild or after the world is destroyed.
- **Revision**: each region has a `DesiredRevision`, bumped by every geometry, settings or provider change. A result is published only if it was built for the current revision.

## Using the subsystem (game thread only)

```cpp
#include "Subsystem/CustomNavigationWorldSubsystem.h"

UCustomNavigationWorldSubsystem* Nav = UCustomNavigationWorldSubsystem::Get(GetWorld()); // Game, PIE and Editor worlds

// 1. Register a provider (the subsystem holds a shared ref until you unregister it).
TSharedRef<FMyProvider> Provider = MakeShared<FMyProvider>(/*...*/);
FCustomNavGeometryProviderHandle Handle = Nav->RegisterGeometryProvider(Provider, /*Priority*/ 0);

// 2. Request a region. Returns the desired revision (0 = rejected, e.g. RegionId is None).
FCustomNavRegionRequest Request;
Request.Key = FCustomNavRegionKey(TEXT("Arena"), TEXT("Default"));
Request.WorldBounds = FBox(FVector(-5000, -5000, -200), FVector(5000, 5000, 800));
Request.Settings.AgentRadius = 40.f;           // FCustomNavBuildSettings, all distances in cm
const uint64 Revision = Nav->RequestRegionBuild(Request);

// 3. Get the result: subscribe, or poll.
Nav->OnRegionBuildFinished.AddLambda([Nav](const FCustomNavRegionKey& Key, const FCustomNavRegionStatus& Status)
{
	if (Status.LastOutcome == ECustomNavBuildStatus::Success)
	{
		FCustomNavRegionMeshPtr Mesh = Nav->GetPublishedRegion(Key);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("%s"), *Status.LastDiagnostics.ToString());
	}
});

// 4. Tell the subsystem when geometry changes (old AND new bounds), or when everything changes.
Nav->InvalidateGeometry(OldBounds);
Nav->InvalidateGeometry(NewBounds);
Nav->InvalidateAll();

// 5. Clean up.
Nav->RemoveRegion(Request.Key);
Nav->UnregisterGeometryProvider(Handle);   // also invalidates all regions
```

Other calls:
- `GetRegionStatus(Key)` returns `FCustomNavRegionStatus`: state, last outcome, revisions, `bPublishedIsStale`, `bDynamicCorrectnessUnsupported`, diagnostics and `DiscardedCompletions`.
- `GetPublishedRegion(Key, bAllowStale)`: by default returns nothing while the mesh is older than the desired revision. Pass `true` to keep drawing the last good mesh.
- `HasRegion`, `GetRegionKeys`, `IsBuildRunning`, `IsClosing`.
- `FlushPendingBuilds()` starts the next due pending build now instead of on the next ticker tick (debounce still applies).
- `SetSchedulingPolicy(FCustomNavSchedulingPolicy)`, `NumPendingRegions()`, `NumDeferredRegions()`: see Scheduling below.
- `ProcessCompletedBuilds(BudgetSeconds = -1)` applies finished builds now instead of on the next ticker tick. Normally not needed.

Rules for requests:
- A request identical to the last one (same bounds and `Settings.Equals`) that is pending, building or ready returns the existing revision and starts nothing.
- An identical request after a failure retries the build.
- A different request bumps the revision and cancels the running build of that region.

### Scheduling

`FCustomNavSchedulingPolicy` (per world, `SetSchedulingPolicy`):

| Field | Default | Meaning |
|---|---|---|
| `DebounceSeconds` | 0.1 | A dirty region waits until it has had no new change for this long. |
| `MaxLatencySeconds` | 1.0 | ...but starts no later than this after its first change, even if changes keep coming. |
| `MaxPendingRegions` | 64 | Size of the pending queue. Further dirty regions become `Deferred` (0 = no limit). |
| `bPublishStaleUnderChurn` | true | Allows the starvation guard below. When false, every change cancels the running build and only current meshes are published. |

Rules:
- Among due regions the oldest queued starts first. A region still inside its debounce window does not block others. Repeated changes keep a region's place in the queue.
- **No starvation.** A change normally cancels the running build of that region. Once the region's oldest unpublished change is `MaxLatencySeconds` old, the running build is no longer cancelled. If it finishes while newer changes are pending, its mesh is published **as stale** (`bPublishedIsStale`, warning `PublishedUnderChurn`) and the next build follows. So geometry that changes every frame still gets a fresh mesh about every `MaxLatencySeconds`, readable with `GetPublishedRegion(Key, true)`. `GetPublishedRegion(Key)` without the flag keeps returning only a current mesh. A [tiled region](#tiled-regions) gets the same guarantee by freezing its batch of tiles.
- **The guard covers geometry changes only.** A stale mesh is published only if the build had the same inputs as the region has now, just older geometry. Registering or unregistering a provider, changing a region's bounds or settings, removing and re-creating a region, and a world origin shift all drop the protection, cancel the running build and discard its result. Each such change bumps the region's input generation; the build token carries the generation it was collected with, and every result is checked against it when it is applied. So a mesh built from a provider that has gone away is never published, even if the job had already finished and its result was waiting in the queue, and a later geometry change cannot restore the protection for that job.
- **One collection per region per pass.** Providers run on the game thread inside `FlushPendingBuilds`. The only exception is a tiled region that freezes its batch: it collects all the tiles the batch still misses in that pass. A provider that invalidates the subsystem from `CollectGeometry` does not cause a retry in the same pass: the region stays pending and is tried again on the next tick. A nested `FlushPendingBuilds` is ignored for the whole pass, whether it comes from a provider or from an `OnRegionBuildFinished` listener reacting to a synchronous failure; whatever it wanted to start waits for the next tick. A listener that keeps retrying a failing region therefore makes one attempt per pass instead of recursing. If the region is removed or re-created during collection, the collected snapshot is dropped; each region record has its own instance id, so a re-created region with the same key and revision never receives the old result.
- **Deferred.** Overflow regions wait in FIFO order with state `Deferred` and move to the pending queue as soon as room frees. Each region is queued at most once, so memory is bounded by the region count.

### Region states

`ECustomNavRegionState`:

| State | Meaning |
|---|---|
| `Pending` | The region is dirty and waiting for the build slot (or for its debounce). |
| `Deferred` | The region is dirty, but the pending queue is full (`MaxPendingRegions`). It waits for room. |
| `Building` | Its job is running. |
| `Ready` | The published mesh matches the desired revision. |
| `Failed` | The last attempt for the desired revision did not succeed. |
| `Idle` | Anything else. |

`ECustomNavBuildStatus` (last outcome):

| Outcome | Meaning |
|---|---|
| `Success` | A mesh was published. |
| `NoGeometry` | Providers gave no usable triangles. |
| `NoWalkableSurface` | The geometry was valid, but nothing walkable is left. |
| `InvalidInput` | Snapshot validation failed, or the voxelized input exceeds a Recast capacity limit (`OutputTooLarge`). |
| `CollectionFailed` | A provider failed, or providers conflicted. |
| `BuildFailed` | A Recast stage, the Detour navmesh (`DetourBuildFailed`) or an allocation failed. |
| `Cancelled` | The build was cancelled. |

## Path queries

Every published mesh also carries a read-only Detour navmesh (`FCustomNavRegionMesh::DetourMesh`), built on the worker as one tile from the Recast polygon mesh. Area ids are kept, polygons with a walkable area get the walkable flag, and the detail mesh is included when `bBuildDetailMesh` is on (heights then follow the detail mesh). With it off, Detour uses the polygon heights. Both are searchable. A Detour failure fails the build with `BuildFailed`, and its allocations are released.

```cpp
#include "Data/Struct/CustomNavigationPathRequest.h"
#include "Data/Struct/CustomNavigationPathResult.h"
#include "Subsystem/CustomNavigationWorldSubsystem.h"

FCustomNavPathRequest Request;
Request.Key = FCustomNavRegionKey(TEXT("Arena"), TEXT("Default"));   // region and agent profile
Request.Start = StartLocation;                                       // world space [cm]
Request.Goal = GoalLocation;
Request.ProjectionExtent = FVector(50.0, 50.0, 250.0);               // half size of the box searched around each endpoint (the default)
Request.Limits.MaxSearchNodes = 2048;                                // FCustomNavPathLimits, defaults shown
Request.Limits.MaxCorridorPolygons = 256;
Request.Limits.MaxWaypoints = 256;

const FCustomNavPathResult Result = Nav->FindPath(Request);
if (Result.HasRoute())   // Complete or Partial
{
	for (const FVector& Waypoint : Result.Waypoints)   // world space, start and end included
	{
		// ...
	}
}
UE_LOG(LogTemp, Log, TEXT("%s on revision %llu"), *UEnum::GetValueAsString(Result.Status), Result.Revision);
```

`ECustomNavPathStatus`:

| Status | Meaning |
|---|---|
| `Complete` | The route reaches the goal's projection onto the navmesh. |
| `Partial` | The goal cannot be reached. The route ends at the reachable navmesh point closest to the projected goal. |
| `InvalidInput` | No region id, a non-finite start, goal or extent, an endpoint outside the selected mesh's local float range, an extent component ≤ 0 or above `FCustomNavPathRequest::MaxProjectionExtent` (100000 cm), or limits out of range (`MaxSearchNodes` 4..65535, buffers 1..65535). |
| `MeshUnavailable` | The region has no current navmesh for this agent profile (see the rules below). |
| `StartOffMesh` | No walkable polygon within `ProjectionExtent` of the start. Checked first, so both endpoints off the mesh report this. |
| `GoalOffMesh` | No walkable polygon within `ProjectionExtent` of the goal. |
| `QueryLimitExceeded` | The search ran out of nodes, or the route needs more corridor polygons or waypoints than the limits allow. |
| `QueryFailed` | Detour reported an unexpected failure. |
| `StartUnloaded`, `GoalUnloaded` | `FCustomNavRuntime` only: no walkable polygon near the endpoint, and its box reaches a tile of a [caller-driven region](#tile-residency) that is not loaded. |

Rules:
- **Game thread only**, synchronous. The subsystem reuses one Detour query object and its node pool while the node limit stays the same or grows. A smaller limit than the last query's replaces the pool, so the limit always holds.
- **Only the current mesh is searched**: the one `GetPublishedRegion(Key)` returns, built for the region's desired revision. Before the first publication, while a replacement is pending or building, after a failed rebuild, after `RemoveRegion` and after a world origin shift the result is `MeshUnavailable`. A stale mesh (`bAllowStale`) is never searched, because a route on it could cross geometry that has appeared since. Obsolete results are discarded before publication, so they are never searchable either. Once the replacement is published, queries use it.
- `Result.Revision` is the revision of the searched mesh. It is 0 only for `InvalidInput` and `MeshUnavailable`, where no mesh was used.
- Only `Complete` and `Partial` come with waypoints. Every other status has an empty `Waypoints` array, never a cut route.
- All walkable areas cost the same (Detour's default filter). There are no area costs or off-mesh links yet.
- A region can contain up to 32,767 Detour polygons. Larger builds report `OutputTooLarge` without publishing a queryable tile.
- A held `FCustomNavRegionMeshPtr` keeps its Detour navmesh alive, but `FindPath` always looks the mesh up by key.

## Tiled regions

A tiled region is still one region key and one published mesh, but it is built as a grid of square tiles that Detour joins into one navmesh. A geometry change then rebakes only the tiles whose padded input overlaps it; the other tiles are reinstalled from their cached data.

```cpp
FCustomNavRegionRequest Request;
Request.Key = FCustomNavRegionKey(TEXT("Arena"), TEXT("Default"));
Request.Settings.CellSize = 20.f;
Request.Settings.bBuildTiles = true;
Request.Settings.TileSizeCells = 60;   // 60 * 20 cm = 1200 cm tiles
// A whole number of tiles along X and Y: here 2 x 2 tiles around Center. Z is free.
Request.WorldBounds = FBox(Center + FVector(-1200.0, -1200.0, -100.0), Center + FVector(1200.0, 1200.0, 600.0));
Nav->RequestRegionBuild(Request);
```

- **Grid.** The tile size is `TileSizeCells` (16..4096) cells of `CellSize`. Tile (0, 0) is at the region's minimum X and Y. The region must be a whole number of tiles on both horizontal axes, at most 256 tiles and 65536 cm wide, and the tiles must fit Detour's 32-bit polygon references. Anything else fails before any collection with `InvalidInput` and an `InvalidTileGrid` error naming the problem.
- **Core and input bounds.** A tile's output covers its core bounds. Its input adds `ceil(AgentRadius / CellSize) + 3` cells on every horizontal side, so both tiles at a seam erode and trace contours from the same cells and Detour can connect them. At the region's outer edge the input is cut to the region plus the same four-cell clip slack as a single-region build, so geometry past the region never reaches a tile.
- **Seams.** An agent crosses a seam by the same rules as inside a tile. Each tile checks `AgentMaxClimb` and `AgentHeight` against the neighbour's cells in its padded input and closes the border edges nobody can cross, before Detour links the tiles. A border edge is linked to every polygon it touches on the other side. If a tile still runs out of link storage (many storeys on one seam), the mesh is published without the remaining links and with a `TileLinksMissing` warning.
- **Dirty tiles.** `InvalidateGeometry(Bounds)` marks every tile whose input bounds intersect `Bounds`; near a seam that includes the neighbour. An edit within the clip slack just outside the region marks the outer tiles. The first build, and any change of bounds, settings, providers or the world origin, marks every tile. `GetRegionStatus(Key).DirtyTiles` lists the tiles waiting for a rebuild.
- **Scheduling.** Tiles use the same single build thread as everything else. Each scheduler pass collects and launches at most one tile, so the game-thread collection work of a large region is spread over frames. The tile that has gone unchanged the longest bakes first, and a tile that already lost its result to an edit goes last, so a tile that keeps changing does not hold up the others. A geometry edit during a batch does not cancel it unless it touches the tile currently on the worker; the edit's tiles join the batch, and those that were already baked are baked again.
- **Constant changes.** Edits that arrive faster than the batch is baked would keep it from ever completing. Once the region has gone `MaxLatencySeconds` without an update, its tiles no longer wait for the debounce, and as soon as every tile the batch still misses has lost its work to an edit at least once, those tiles are collected together in one pass and the batch is **frozen**: later edits wait for the next batch, and the frozen one is published as stale (`bPublishedIsStale`, warning `PublishedUnderChurn`). It is the complete mesh of the moment it was frozen, never a mixture of tiles from different moments. The game-thread cost of that pass grows with the number of tiles that keep changing, not with the size of the region; a region whose every tile changes all the time collects all of them at once and bakes each about twice per publication. A change of providers, bounds, settings or the world origin drops a frozen batch. With `bPublishStaleUnderChurn` off nothing is frozen, and the region publishes once its tiles stay unchanged long enough.
- **Publication.** When every dirty tile has a result for the current revision (or the revision the batch was frozen at), the game thread assembles a fresh Detour navmesh from the cached data of the clean tiles and the new data of the rebuilt ones and publishes it with its revision, all at once. A tile with no walkable surface is a valid empty tile: it removes the tile's earlier polygons. If any tile fails (collection, Recast or Detour insertion), the whole batch is discarded with a `TileBuildFailed` or `TileAssemblyFailed` error, the last published mesh stays available as a stale mesh, the batch's tiles stay dirty, and an identical request retries them. Results built for an older revision, a removed or re-created region, or the frame before a world origin shift are discarded, as for single-region builds.
- **Queries.** `FindPath` works as for a single region. Routes cross seams in both directions; a route that would need a removed crossing is `Partial`. While a batch is pending, current-only queries report `MeshUnavailable`.
- **Output.** `FCustomNavRegionMesh::Tiles` has one `FCustomNavTileInfo` per tile in grid order (empty tiles included): coordinates, core bounds, the revision its data was baked for, collection and bake time, input triangles, polygons, Detour data size and `bRebuilt`. `NumRebuiltTiles()` counts the tiles baked for this publication. `StageTimingsMs` adds `TileAssembly` (the game-thread candidate assembly) to the summed Recast stages of the rebuilt tiles. `FCustomNavRegionStatus` adds `DirtyTiles`, `TilesBaked` (tiles baked by Recast so far) and `TileCacheBytes` (cached tile data kept next to the published mesh).

### Baseline

`CustomNavigation.Tiles.Baseline` builds the default path test scene (2000 × 2000 cm of floor with blocks) twice: once as a single region and once as a 2 × 2 tiled region (CellSize 20, 1200 cm tiles). In each it then adds a 200 × 200 cm obstacle inside tile (1, 1), rebuilds and queries the changed route. The test checks that the two meshes match: walkable area and route length within 10%, the edit rebakes one tile. It writes the measurements to the test log. One run on the Development editor (`-nullrhi`, jobs run inline on the manual executor, so there is no queue wait); a second run agreed within 0.2 ms:

| | Single region | Tiled 2 × 2 |
|---|---|---|
| First build: jobs | 1 | 4 |
| First build: game thread (collection, snapshot, dispatch) | 0.02 ms | 0.07 ms |
| First build: bake and publish | 2.22 ms | 2.46 ms |
| Edit: dirty tiles / jobs | 1 (whole region) | 1 of 4 tiles |
| Edit: input triangles rebaked | whole region | 102 (tile (1, 1)) |
| Edit: game thread (collection, snapshot, dispatch) | 0.02 ms | 0.02 ms |
| Edit: Recast and Detour bake | 2.07 ms | 0.65 ms |
| Edit: tile assembly | n/a | 0.01 ms |
| Edit: time until the changed route can be queried | 2.08 ms | 0.67 ms |
| Published mesh after the edit | 31 polygons, 12213 bytes | 31 polygons, 17121 bytes |
| Tile cache kept next to the mesh | 0 bytes | 18809 bytes |
| Walkable area / route length | 2922600 cm² / 1052 cm | 2943000 cm² / 1045 cm |

The scene is small, so the times are noisy and only their ratio matters: the edit rebakes a quarter of the input, and assembling the navmesh from cached tiles costs about 0.01 ms. Peak memory is not measured separately; the cost of tiling is the serialized tile cache, which is about the size of the published mesh, and the link storage each tile reserves for its seams (12 bytes per border cell).

### Try it in the editor

1. Place a **Custom Navigation Debug Actor** at the world origin and keep its default 4400 × 4400 cm build volume and `bUseHardcodedTestScene`.
2. Under **Settings**, set `CellSize` to 20, turn on `bBuildTiles` and set `TileSizeCells` to 110 (2200 cm tiles, a 2 × 2 grid). The draw component outlines every tile's core bounds: orange for tiles baked for the drawn mesh, blue for tiles reinstalled from cached data, thick red for tiles waiting for a rebuild. `LastBuildSummary` ends with `tiles R rebuilt, U reused; collect …, bake …, assembly … ms`.
3. Set `PathStart` to (-1500, -1500, 50) and `PathGoal` to (1500, -1500, 50) and click **Preview Path**. The straight route crosses the seam at X = 0, south of the test scene's blocks.
4. Place an `ACustomNavigationDemoBox` at (0, -1500, 0), set its extent to (100, 500, 150) and add it to `BoxSourceActors`. The first box registers the actor's box provider, which rebuilds every tile once. The box is now a wall on the seam across the route, and the route goes around its northern end.
5. Drag the box along the seam to (0, -1300, 0). Only the two southern tiles, whose padded input overlaps its old or new position, are outlined red until they are rebuilt and then orange; the northern tiles stay blue, the summary reports 2 rebuilt and 2 reused tiles, and the route follows the wall once the new revision is published.
6. Move the box to (-1500, 1200, 0), then to (-1500, 1000, 0). The second move stays inside tile (0, 1), away from the seams, and rebuilds only that tile.

## Data-only runtime

`FCustomNavRuntime` builds tiled regions and answers path and [spatial queries](#spatial-queries) without a `UWorld`, a tick or a callback. The caller supplies the geometry as immutable chunks, submits work from any thread and polls the results by handle. One builder bakes tiles and publishes meshes. A configurable set of query workers searches the published meshes. All workers sleep while idle. The runtime does not use the world subsystem, and the subsystem does not use the runtime; both build tiles with the same code. Chaos, Box3D and ECS code stay in the calling project.

```cpp
#include "Runtime/CustomNavigationRuntime.h"

FCustomNavRuntimeConfig Config;                  // limits, see below
const TUniquePtr<FCustomNavRuntime> Runtime = FCustomNavRuntime::Create(Config);   // nullptr for an invalid configuration or failed worker startup

// Geometry: shared, so a submitted chunk must never change; changed geometry needs a new chunk.
// One chunk per source and per tile-sized piece keeps rebuilds cheap.
const TSharedRef<FCustomNavGeometryChunk> Floor = MakeShared<FCustomNavGeometryChunk>();
Floor->Vertices = { /* world space [cm] */ };
Floor->Indices = { /* triangles, wound like a provider's */ };

FCustomNavRegionBuildRequest Region;
Region.Region.Key = FCustomNavRegionKey(TEXT("Arena"), TEXT("Default"));
Region.Region.Settings.CellSize = 20.f;
Region.Region.Settings.TileSizeCells = 60;       // bBuildTiles is ignored, the runtime always builds tiles
Region.Region.WorldBounds = FBox(FVector(-1200.0, -1200.0, -100.0), FVector(1200.0, 1200.0, 600.0));
Region.Geometry = {Floor};
const FCustomNavSubmitResult Build = Runtime->SubmitRegion(Region);
if (!Build.IsAccepted())
{
	// QueueFull: collect results and try again later. InvalidInput: Build.Diagnostics says why.
}

// Later, from any thread: ask for a batch of handles at once. Finished ones move to the end of Builds.
TArray<FCustomNavRequestHandle> PendingBuilds = {Build.Handle};
TArray<FCustomNavBuildCompletion> Builds;
Runtime->CollectBuilds(PendingBuilds, Builds);

// A change: all geometry after it, plus the old and new bounds of what changed.
FCustomNavRegionUpdateRequest Update;
Update.Key = Region.Region.Key;
Update.Geometry = {Floor, Obstacle};
Update.DirtyBounds = {ObstacleBounds};
const FCustomNavSubmitResult Rebuild = Runtime->SubmitUpdate(Update);

FCustomNavPathSubmission Path;
Path.Request.Key = Region.Region.Key;
Path.Request.Start = StartLocation;
Path.Request.Goal = GoalLocation;
const FCustomNavSubmitResult Query = Runtime->SubmitPath(Path);
// CollectPaths works like CollectBuilds and returns an FCustomNavPathResult per handle.
```

`ECustomNavSubmitStatus`, the immediate answer to a submission:

| Status | Meaning |
|---|---|
| `Accepted` | The handle yields exactly one terminal result. |
| `QueueFull` | A request, region, resident tile or memory limit is reached. Nothing was queued and the region did not change. |
| `InvalidInput` | Malformed, or too large even for an idle runtime (`SubmissionTooLarge`). |
| `UnknownRegion` | An update, residency change or tile request names a missing region or a different frame, or the grid was replaced while it was being prepared. |
| `ShutDown` | The runtime is shut down. |
| `StaleRevision` | Another update changed the region revision. Rebase the snapshot and dirty bounds before retrying. A tile update or unload named another generation of the tile, or a geometry request another input revision. |
| `MissingInput` | A [residency change](#tile-residency) would leave a resident tile reading a coordinate without input. |
| `UnknownTile` | A tile update names a tile that is not loaded. Load it instead. |

`FCustomNavRuntimeConfig`, fixed for the lifetime of a runtime:

| Limit | Default | Counts |
|---|---|---|
| `NumQueryWorkers` | 4 | Independent query workers, shared by paths and spatial queries. Set to 1 for serial completion or 2–3 to limit query threads. |
| `MaxPathRequests` | 4096 | Queries of every kind (paths, projections, raycasts, reachability searches) that are queued, running or finished and not collected |
| `MaxPathResultBytes` | 32 MiB | Waypoints and reachable polygons. A path reserves room for its `MaxWaypoints`, a reachability search for its `Limits.MaxPolygons` (`EstimateReachabilityResultBytes`); projections and raycasts reserve nothing. A query gives back unused bytes when it finishes. If cancelled while running, it keeps its reservation until the worker has finished with it, even if the cancellation result has already been collected. |
| `MaxBuildRequests` | 256 | Region submissions and tile requests that are waiting, running or finished and not collected. Release-only caller-driven residency requests can exceed this limit within the bound described under [tile residency](#tile-residency). |
| `MaxGeometryBytes` | 256 MiB | Geometry reserved for submissions being prepared or for unfinished builds, the input of caller-driven coordinates, the input of loaded streaming tiles, and declared tile geometry with its per-chunk bounds until it is withdrawn. Every submission counts its chunks in full, also shared ones. A cancelled or replaced build counts until the builder stops reading its geometry, which can be after its result was collected: on `QueueFull`, try again later |
| `MaxRegions` | 64 | Regions that exist. Each keeps its mesh and its cached tiles, bounded by its grid and not by `MaxGeometryBytes` |
| `MaxResidentTiles`, `MaxRetainedMeshBytes` | 4096, 512 MiB | Resident tiles of caller-driven regions and replaced meshes that readers still hold; see [tile residency](#tile-residency) |

Rules:
- **Thread-safe.** Methods may be called from any thread. Destroy the runtime from outside its workers and after callers have stopped using it. Update bounds are mapped to tiles outside the shared lock. An external `Shutdown` or the destructor waits for the workers.
- **One result per handle.** A result waits until it is collected and counts against the limits until then. The collectors process handles in blocks, releasing the shared lock between blocks. They append finished results, keep handles that were still unfinished when looked up, and remove collected and unknown handles. A consumer that stops collecting eventually reaches `QueueFull`. `GetStats()` returns what counts against each limit.
- **Only current meshes.** From acceptance of a build until publication, the affected region has no mesh. A query uses the mesh current when its worker takes the request. Collection checks freshness when extracting each result and turns an already stale result of any query kind into `MeshUnavailable`. Different blocks in one collection call can observe different revisions. An extracted path can become stale before the call returns, so compare its revision with `GetCurrentMesh` when using it later. `Result.Revision`, `FCustomNavBuildCompletion::Revision` and `FCustomNavRegionMesh::Revision` identify the same build.
- **Replaced builds.** A newer submission of a region ends its unfinished build as `Superseded`. Its dirty tiles are carried over, and tiles that were already baked and not touched again are kept. A region is published in one step when every dirty tile has a result, so a mesh never mixes revisions. Right before the swap, under the same lock that accepts changes, the finished build is compared with the region's current grid, tile generations, revisions and inputs; if any differs, the build is dropped and frees its memory. Every request still gets exactly one final result.
- **Failed builds.** A tile that fails ends the build with its status and a `TileBuildFailed` error. Geometry is checked when a tile it reaches is baked, so a malformed chunk outside the region or in a tile that an update does not touch is not reported. The region has no mesh, and the next update bakes the failed build's tiles again together with its own. The same holds for a build ended by `Cancel`.
- **Updates** pass all geometry of the region, not only what changed, and the bounds of everything that changed since the last accepted submission. Share the unchanged chunks and pass a new chunk for what changed: the runtime remembers the bounds of a chunk it has seen. Use the last accepted build submission's `Revision` as `ExpectedRevision` when preparing an update across calls or threads. The runtime checks that revision at entry and rejects another update that wins admission during preparation. A dirty box with `Min > Max` is `InvalidInput`. An update refused with `QueueFull` changed nothing, so its bounds belong in the next one. An update that touches no tile of a finished region completes at once and the mesh stays current.
- **Coordinate frame.** `CoordinateFrame` is a number the caller changes when its world origin moves. Updates and queries must name the frame of the region. Submitting a region in another frame replaces it and ends its outstanding work, like removing it first. Every accepted region submission invalidates the previous tile keys through its grid revision; see [tile keys](#tile-keys).
- **Cancellation.** `Cancel(Handle)` ends a queued or running request at once as `Cancelled`. The result still has to be collected. A cancelled build stops at its next cancellation check. Cancellation skips a query that has yet to start; a search already running finishes and its result is dropped.
- **Shutdown.** `Shutdown` ends every unfinished request as `Cancelled`, removes all regions and tells all workers to stop. Calls from any navigation worker request the stop and return. A call to `Shutdown` or destruction from outside the navigation workers also joins all workers. Finished results can still be collected and previously found routes come back as `MeshUnavailable` because their region is gone.
- **Order.** Queries take work from the queue in submission order. With multiple query workers, later requests can finish sooner. Match results by handle. Regions are built one at a time; one that is submitted again goes behind the others that wait, so constant changes to one region do not hold up the rest. There is no debounce and no stale publication: a region that changes faster than it builds has no mesh until the changes pause.
- `GetCurrentMesh(Key)` returns the published `FCustomNavRegionMeshPtr`, for example to draw it. It stays alive as long as you hold it.

### Streaming tiles

A region submitted with `Mode = ECustomNavRegionMode::Streaming`, default `Residency = AllTiles`, and no geometry sets up the grid with every tile unloaded. Its submission completes at once as `NoGeometry`, and the region has no mesh until a tile is loaded. Its tiles are then loaded, updated and unloaded one at a time, from any thread. By default a tile takes its padded geometry directly; with `Source = ECustomNavTileInputSource::Registry` it reads [geometry declared per tile coordinate](#declared-tile-geometry), which neighbours share. For residency changes that span several tiles in one request across neighbouring tile coordinates, use [caller-driven tile residency](#tile-residency) instead. A region cannot select both modes.

```cpp
FCustomNavRegionBuildRequest Streamed = Region;
Streamed.Mode = ECustomNavRegionMode::Streaming;
Streamed.Geometry.Reset();
const FCustomNavSubmitResult Setup = Runtime->SubmitRegion(Streamed);
if (!Setup.IsAccepted())
{
	return;
}

FCustomNavTileResolveRequest Where;
Where.Region = Streamed.Region.Key;
Where.CoordinateFrame = Streamed.CoordinateFrame;
Where.ExpectedGridRevision = Setup.GridRevision; // input belongs to this accepted grid
Where.Point = AgentLocation;
const FCustomNavTileResolveResult Tile = Runtime->ResolveTile(Where);
if (!Tile.IsResolved())
{
	return;                                      // Tile.Status says why, e.g. OutsideGrid
}

FCustomNavTileLoadRequest Load;
Load.Key = Tile.Key;
Load.InputRevision = 1;                          // the caller's version of the tile's input
Load.Geometry = {Floor};                         // everything the tile's padded input bounds reach
const FCustomNavSubmitResult Loaded = Runtime->SubmitTileLoad(Load);
if (!Loaded.IsAccepted())
{
	return;
}
// Loaded.Generation names this load of the tile; updates and unloads must repeat it.

TArray<FCustomNavRequestHandle> PendingTiles = {Loaded.Handle};
TArray<FCustomNavTileCompletion> Tiles;
Runtime->CollectTiles(PendingTiles, Tiles);      // like CollectBuilds

FCustomNavTileUnloadRequest Unload;
Unload.Key = Load.Key;
Unload.ExpectedGeneration = Loaded.Generation;
const FCustomNavSubmitResult Unloaded = Runtime->SubmitTileUnload(Unload);
```

- **Own input.** With the default `Source` a tile is baked from its own geometry alone. Pass everything its padded input bounds reach, also the parts of its neighbours' geometry near the seams, or its edges will not match theirs. The runtime keeps the geometry for as long as the tile is loaded, so the caller may drop its references when the call returns. Loaded input counts against `MaxGeometryBytes`.
- **Publication.** A tile change makes the region rebuild that tile and publish again with every loaded tile; changes that arrive meanwhile join the same publication. As for every build, the region has no mesh from the change until the publication. Every waiting tile request completes with the publication: its `Revision` is the mesh's revision, or of the empty region when the last tile was unloaded (`NoGeometry`). A failed build fails all of them; the next tile change bakes the failed tiles again.
- **Generations.** Every accepted load of an unloaded tile gets a new generation, unique within the runtime. An update or unload with another generation is `StaleRevision`. A bake that began before an unload is never published after the tile is loaded again, even with the same `InputRevision`: the runtime numbers every accepted change itself.
- **Duplicates.** A load of a loaded tile with the same `InputRevision`, or an update with the input the tile already has, bakes nothing. It completes at once while the region is published; while the region builds for other changes it waits for that build and shares its result, failures included. After a failed build it starts the build again, which bakes the failed tiles once more. A load with another `InputRevision` is `InvalidInput`; use an update.
- **Lifecycle answers.** An unload of a tile that is not loaded is accepted and completes at once as `Success` without touching the mesh, with the current revision, or 0 while the region builds; an unfinished unload of the same generation makes it wait and join that one; a different generation returns `StaleRevision`. An update of such a tile is `UnknownTile`. A tile outside the grid, a tile request for a region that is not streaming and `SubmitUpdate` for a streaming region are `InvalidInput` with an `InvalidTileRequest` error.
- **Replaced and cancelled requests.** A later change of the same tile ends the unfinished one as `Superseded`. `Cancel` ends a tile request as `Cancelled`; when no duplicate still waits for it, the change is withdrawn: the tile returns to what the last finished build was for, and the region is built again. Submitting or removing the region ends all its tile requests as `Superseded` or `Cancelled` and drops its loaded tiles with their geometry; `Shutdown` cancels them too.
- **Not yet.** There is no residency budget that unloads tiles by itself.

### Declared tile geometry

`SubmitTileGeometry` tells a streaming region what one tile coordinate contains, whether or not that tile is loaded. A tile loaded with `Source = Registry` is baked from every declaration that reaches it, so an unloaded neighbour pads its seam without being queryable.

```cpp
FCustomNavTileGeometryRequest Declare;
Declare.Key = Load.Key;
Declare.ExpectedInputRevision = 0;               // nothing declared yet; later the last InputRevision
Declare.Geometry = {Floor};
const FCustomNavSubmitResult Declared = Runtime->SubmitTileGeometry(Declare);
// The next change of this coordinate names Declared.InputRevision.

Declare.Key.Coord = FIntPoint(1, 0);             // a neighbour that is known to hold nothing
Declare.Operation = ECustomNavTileGeometryOperation::DeclareEmpty;
Declare.Geometry.Reset();
const FCustomNavSubmitResult DeclaredEmpty = Runtime->SubmitTileGeometry(Declare);

FCustomNavTileLoadRequest Shared;
Shared.Key = Load.Key;
Shared.Source = ECustomNavTileInputSource::Registry; // brings no geometry of its own
const FCustomNavSubmitResult SharedLoad = Runtime->SubmitTileLoad(Shared);

FCustomNavTileState TileState;
const bool bIsKnown = Runtime->GetTileState(Shared.Key, TileState);
```

- **Three states.** A coordinate is `Missing` until it is declared, then `Available` or `ExplicitlyEmpty`. `SetGeometry` replaces its complete contribution and requires indexed geometry or solid volumes. `DeclareEmpty` says it holds nothing, `Withdraw` makes it `Missing` again. Unsupported operation or tile input source values are `InvalidInput`.
- **Required input.** A tile needs a declaration for its own coordinate and for every neighbour its padded bounds reach. While one is `Missing`, the tile stays loaded but is left out of the navmesh, its requests end as `MissingInput` with a `TileInputMissing` error per coordinate, and `GetTileState` reports `Pending` with the coordinates. The last missing declaration bakes it without another request. Geometry of a coordinate farther away that reaches the tile is baked in too, but not required.
- **Residency is separate.** Unloading a tile keeps its declared geometry, and declaring geometry loads nothing. `FCustomNavTileState::Query` is `Unloaded`, `Pending` (waiting for input or for the region's build), `ResidentEmpty` or `ResidentMesh`.
- **Changes.** Every loaded registry tile that needs the coordinate, or that its old or new geometry reaches, is baked again, and the request completes with that publication through `CollectTiles`. When there is none, or each still waits for other input too, it completes at once as `Success` and the navmesh stays current. Withdrawing input takes the tiles that need it out of the navmesh. A later change of the coordinate ends an unfinished one as `Superseded`; `Cancel` ends only the request and keeps the declaration.
- **Revisions.** Each change gives the coordinate a new, higher `InputRevision`; another `ExpectedInputRevision` is `StaleRevision`. `FCustomNavTileInfo::InputContributors` lists the coordinates and revisions a published tile was baked from. A change of any of them, or a new declaration that reaches the tile, keeps an unfinished bake out of the navmesh; a declaration that reaches no tile of the build does not delay it.
- **Ownership.** The runtime shares the chunks, so never change them after the submission; dropping your references is safe. They are held until they are replaced or withdrawn, the region is submitted again or removed, or the runtime shuts down, and are freed once no running bake reads them. The submission reserves the geometry and measured-bounds storage before reading vertices on the calling thread, outside the lock. Tile cache and retained mesh accounting include contributor records.

#### Tile keys

`FCustomNavTileKey` names a tile by region, `CoordinateFrame`, grid coordinate and `GridRevision`; all four are compared and hashed. The grid identity is the accepted `SubmitRegion` result's `GridRevision`, unique across runtimes in the process. It is separate from the mesh publication `Revision` and tile load `Generation`. Callers constructing keys directly must supply that grid identity. `ResolveTile` finds the key of the tile that owns a world point, in any region mode and whether or not the tile is loaded. Nominal grid coordinates follow this calculation:

```
Coord = floor((Point.XY - WorldBounds.Min.XY) / TileWidth)      // TileWidth = TileSizeCells * CellSize, double precision
```

- **Half-open tiles.** Lookup compares shared double-precision core edges directly. A seam belongs to the tile on the positive side and the submitted region maximum is excluded, including grids within the permitted alignment tolerance. Grids whose core edges or raster and clip padding cannot preserve cell alignment and the world-space seam precision budget at world-coordinate precision are refused.
- **No clamping.** A point outside the grid is `OutsideGrid`, one that is not finite `InvalidPoint`, and a missing region, another frame or a mismatched `ExpectedGridRevision` is `UnknownRegion`. The key of such a result is refused by the tile requests.
- **Grid-specific lookup.** Set `ExpectedGridRevision` when the point or geometry belongs to a known grid, such as a prior accepted region submission. Lookup checks that identity under the same lock as resolution. Leaving it unset resolves against the current grid in the requested frame.
- **Storeys share a key.** The height of the point selects nothing. All walkable surfaces over a tile are baked into one Detour tile at layer 0, and are loaded and unloaded together. Tell them apart with a [projection](#spatial-queries). Polygon references belong to one published mesh, not to the key.
- **Replaced grids.** Each accepted region submission establishes a new `GridRevision`, even when `CoordinateFrame` is reused. Old keys return `UnknownRegion` and accepted outstanding work ends as `Superseded`. Removing and recreating a region or restarting the runtime in the same process also invalidates its old keys. Keys remain usable across tile loads, updates and unloads within the same grid.

### Spatial queries

Three more queries share the path queue: its request and memory limits, its order, cancellation, shutdown and the freshness check at collection. A query worker runs each on the mesh that is current when it takes the query, off the game thread, and the result names that mesh's revision.

```cpp
FCustomNavProjectionSubmission Projection;
Projection.Request.Key = Region.Region.Key;
Projection.Request.Point = Location;
Projection.Request.Extent = FVector(50.0, 50.0, 250.0);    // half size of the search box [cm]
Projection.Request.Filter.ExcludeArea(WaterArea);           // optional, for all three queries; paths have no filter
const FCustomNavSubmitResult Projected = Runtime->SubmitProjection(Projection);

FCustomNavRaycastSubmission Ray;
Ray.Request.Key = Region.Region.Key;
Ray.Request.Start.Location = From;                          // or Start.Polygon from an earlier result
Ray.Request.End = To;
const FCustomNavSubmitResult Traced = Runtime->SubmitRaycast(Ray);

FCustomNavReachabilitySubmission Reach;
Reach.Request.Key = Region.Region.Key;
Reach.Request.Start.Location = From;
Reach.Request.MaxCost = 1500.f;                             // centimetres on areas of cost 1
Reach.Request.AreaCosts = {{MudArea, 3.f}};                 // cost per centimetre; unlisted areas cost 1
Reach.Request.Limits.MaxSearchNodes = 2048;                 // portal-entry states the search may discover
Reach.Request.Limits.MaxPolygons = 256;                     // polygons the result may hold
const FCustomNavSubmitResult Reached = Runtime->SubmitReachability(Reach);

// CollectProjections, CollectRaycasts and CollectReachability work like CollectPaths. Each takes only its own kind:
// it drops handles of builds and of other query kinds from its input, and their results wait for their own collector.
```

| Query | Does | Result |
|---|---|---|
| Projection | Finds the navmesh point nearest to `Point` inside the box around it. Every tile the box reaches is searched, so a box across a seam finds the surface on either side; over stacked floors the nearest surface in the box wins. | `Location` (inside the box), `Polygon`, `Area` |
| Raycast | Traces along the surface from the start toward `End`, like Detour's raycast: in 2D, ignoring the height of `End`, so it suits short checks on one storey. It crosses connected seams; a mesh edge, an unconnected seam or a polygon the filter excludes stops it. | `bIsBlocked`, `Fraction`, `Location`, `HitNormal` (horizontal, toward the start; zero if the trace runs exactly through a polygon corner), `StartPolygon`, `EndPolygon` |
| Reachability | Dijkstra from the start polygon over connected polygons and tiles, up to `MaxCost`. A step costs the distance between the points where the search enters two polygons (portal midpoints, as in Detour's own searches) times the area cost of the polygon it runs in. | `Polygons` in order of cost, the start first: polygon, entry point, cost, area; `Truncation` |

`ECustomNavQueryStatus`, the outcome of a spatial query:

| Status | Meaning |
|---|---|
| `Success` | The query ran. A blocked raycast and a truncated reachability search are successes too. |
| `NoSurface` | The region has a mesh, but no polygon the filter allows inside the box: the projection's box or the start's `ProjectionExtent`. |
| `InvalidStart` | `Start.Polygon` names another revision, is not a polygon of the mesh, or is excluded by the filter. |
| `InvalidInput` | A point is too far from the region's origin for Detour's floats. Malformed requests are refused at submission instead. |
| `MeshUnavailable` | No current mesh: the region does not exist, is in another frame or is being built, or it was rebuilt or removed before the result was collected. No revision. |
| `QueryLimitExceeded` | A raycast crossed more than `MaxVisitedPolygons` polygons, or a result did not fit the memory limit. |
| `QueryFailed` | Detour failed, for example out of memory. |
| `Cancelled` | Cancelled, or the runtime shut down. No revision. |
| `Unloaded` | As `NoSurface`, but the box reaches a tile of a [caller-driven region](#tile-residency) that is not loaded, so the surface may be there. |

- **Polygon references.** `FCustomNavPolygonRef` is a revision and a Detour polygon id. Every publication assembles a new navmesh and reuses the ids, so a query accepts `Start.Polygon` only on the revision it names; after a rebuild, project again. Revisions are counted per runtime, so pass a reference only to the runtime that returned it.
- **Area filter.** `FCustomNavAreaFilter::ExcludeArea` hides the polygons of an area on every tile: a projection skips them, a raycast stops at their edge and a reachability search does not enter them. An excluded start polygon is `InvalidStart`; a start location with no allowed surface in its box is `NoSurface`.
- **Truncation.** `Limits.MaxSearchNodes` caps the portal-entry states a reachability search may discover (its work) and `Limits.MaxPolygons` the polygons it may return (its memory). Reaching one ends the search with `Truncation` set to `SearchLimit` or `OutputLimit`. The polygons returned keep their order and final costs, but others within the budget are missing.

### Tile residency

By default the runtime bakes every tile of a region from the geometry of its submission. A region submitted with `Residency = ECustomNavTileResidency::CallerDriven` starts with no tile and no geometry. The caller decides which tiles exist, for example the tiles around the player in a streamed world, and supplies their geometry per tile coordinate. The runtime keeps the grid, rebakes only the tiles a change affects, connects the seams and publishes each change as one revision.

```cpp
FCustomNavRegionBuildRequest Region;
Region.Region = Grid;                                          // key, bounds and settings as for any region
Region.Residency = ECustomNavTileResidency::CallerDriven;      // Geometry must stay empty
Runtime->SubmitRegion(Region);                                 // publishes a mesh without tiles

FCustomNavTileResidencyRequest Change;
Change.Key = Region.Region.Key;
Change.CoordinateFrame = Region.CoordinateFrame;
// With typical 3 x 3 input reach, assuming all nine coordinates exist; {} means known empty.
Change.SetGeometry = {{FIntPoint(3, 1), {}}, {FIntPoint(4, 1), {}}, {FIntPoint(5, 1), {}},
    {FIntPoint(3, 2), {}}, {FIntPoint(4, 2), {Floor42}}, {FIntPoint(5, 2), {Floor52}},
    {FIntPoint(3, 3), {}}, {FIntPoint(4, 3), {}}, {FIntPoint(5, 3), {}}};
Change.LoadTiles = {FIntPoint(4, 2)};
const FCustomNavSubmitResult Result = Runtime->SubmitTileResidency(Change);
// Collected with CollectBuilds like any build. MissingInput: Result.Diagnostics names every missing coordinate.
```

Rules:
- **Input and residency are separate.** A resident tile is part of the navmesh and answers queries. It reads the input of its own coordinate and of every coordinate whose core its padded input reaches. With usual settings these are the eight coordinates around it; `AgentRadius`, the 3-cell border and the clip margin decide. A coordinate with input but no resident tile only pads its neighbours and is never queryable.
- **Missing is not empty.** Each coordinate a resident tile reads needs input: chunks, or an empty array for a coordinate known to hold nothing. A request that would leave a resident tile reading a coordinate without input is refused with `MissingInput`, with one `TileInputMissing` error per tile and coordinate, and changes nothing. This includes removing the input of a coordinate that resident tiles read, unless the same request unloads them. Coordinates outside the grid are `InvalidInput` (`InvalidTileCoordinate`).
- **Chunk placement.** Put each chunk under the coordinate whose core holds it, split at tile borders if it is larger. A tile reads only its own coordinate and its neighbours, so a chunk filed far from where it lies is missed by the tiles it touches. Changing the input of a coordinate rebakes every resident tile that reads it.
- **One revision per request.** Input, loads, unloads and the rebakes they cause form one revision, published in one step. While it builds, the whole region is `MeshUnavailable`; other regions keep answering. A request that touches no resident tile, such as input of a coordinate no resident tile reads, completes at once with the published mesh and revision when the region's last build succeeded and none is running. Otherwise it replaces the running, failed or cancelled build and the region is built again. The new input is used when a tile that reads it loads.
- **Generations.** A loaded tile carries the revision of its load as `FCustomNavTileInfo::Generation`, `InputRevision` names the newest input it read, and `InputContributors` lists the input tiles it read with their revisions. Unloading drops the tile's cached data, cancels its running bake and removes every link to its neighbours. A bake of an older generation or input is never published, also after the tile is loaded again at the same coordinate.
- **Mode and frame.** `SubmitUpdate` refuses caller-driven and streaming regions, and `SubmitTileResidency` requires a caller-driven region, both with `InvalidInput`. A request in another frame is `UnknownRegion`. `SubmitRegion` for the region always forgets its residency and input, also when the request is unchanged, so the caller loads again. `ExpectedRevision` works as for updates.
- **Failures and cancellation.** As for other builds, nothing is published until every dirty tile has a result, and a failed or cancelled build leaves the region without a mesh. `Cancel` ends the build, not the residency change: desired tiles stay loaded. The old cache is released when any running turn drains; the next request, even an empty one, rebuilds the desired survivors.
- **Releases always pass.** A request that only unloads tiles or removes input is accepted even when the build table, the resident tile limit or the retained mesh budget is full, so a caller can always shrink. Each such request adds one build record until it is collected. It frees at least one tile or input coordinate, so the table grows past `MaxBuildRequests` by at most the number of resident tiles and input coordinates. `Shutdown` and `RemoveRegion` work as before.

Queries on a caller-driven region:

| Query lands on | Path | Projection, raycast or reachability start |
|---|---|---|
| A loaded tile with surface in the box | `Complete` or `Partial` | `Success` |
| Loaded tiles only, no surface in the box (an explicitly empty tile, a point far above the floor, a point outside the grid) | `StartOffMesh` / `GoalOffMesh` | `NoSurface` |
| A box that reaches an unloaded tile and finds no surface | `StartUnloaded` / `GoalUnloaded` | `Unloaded` |
| Loaded endpoints with the crossing on an unloaded tile | `Partial`, ending where the loaded tiles end | A raycast is blocked at the last loaded seam |
| A region that is building | `MeshUnavailable` | `MeshUnavailable` |

Runtime staging rejects a candidate with `TileAssemblyFailed` if its serialized tile data exceeds `FCustomNavDetourMesh::MaxTileDataBytes` or its allocated Detour and debug payload exceeds twice that value. Each region's cache and staged bank are separately bounded by this payload limit, plus one active tile output. Diagnostics, maps, assembly allocations and native meshes are excluded.

Limits and memory, besides those of every build:

| Limit | Default | Counts |
|---|---|---|
| `MaxResidentTiles` | 4096 | Desired resident tiles of all caller-driven regions together (`NumResidentTiles`). `TileCacheBytes` estimates allocated Detour and debug payload in cached and staged tiles, sampled after a worker turn. A load past the limit is `QueueFull`. |
| `MaxRetainedMeshBytes` | 512 MiB | Soft admission threshold for replaced or removed region meshes and independently held Detour allocations (`RetainedMeshBytes`). It is sampled at admission; a later retirement can cross it. At the threshold every build submission except a caller-driven release or a streaming tile unload is `QueueFull`. Room returns when readers let go. |
| `MaxGeometryBytes` | 256 MiB | The input of a caller-driven region counts for as long as its coordinate has input (`GeometryBytes`), because a neighbour's rebake reads it again. New input that does not fit is `QueueFull`, input that can never fit `InvalidInput`. Replacing input needs room for the new input while the old one is still held, so near the limit remove the old input in a request of its own first. |

`CustomNavigation.Residency.Streaming` moves a window of 3 × 3 tiles across a 6 × 3 grid of flat floors, one column per request. In a Development editor build, the first window baked 9 tiles in 6.3 ms and was published 7.8 ms after submission. Each step baked the 3 entering tiles in 2.0–2.5 ms and was published after 2.6–4.0 ms, depending on the run. Assembling the Detour navmesh took about 0.01 ms. The runtime held 30–32 KiB of tile cache, 3–4 KiB of input and no retained mesh. Latencies include the test's 1 ms polling.

### Headless runtime benchmark

`NavigationBenchmarks.Runtime` measures full builds, one-tile edits, single paths and bursts of 1,024 paths through the public runtime API. It uses synthetic geometry with real worker threads. After building the host project's Development Editor target with this plugin enabled, run:

```powershell
.\Scripts\Run-RuntimeBenchmark.ps1 -EditorExe 'C:\UE\Engine\Binaries\Win64\UnrealEditor-Cmd.exe' -Project 'C:\Projects\Example\Example.uproject'
```

The runner writes per-run logs, Unreal automation reports and a percentile CSV under the project's `Saved/NavigationBenchmarks` directory. See [runtime benchmark results and methodology](Scripts/RuntimeBenchmark.md). The separate `NavigationBenchmarks.ParallelQueries` test compares one, two, and four query workers with and without a concurrent rebuild. See [parallel query results and Insights capture instructions](Scripts/ParallelQueryBenchmark.md).

## Writing a provider

```cpp
#include "Geometry/CustomNavigationGeometryProvider.h"

class FMyProvider final : public ICustomNavGeometryProvider
{
public:
	virtual ECustomNavCollectStatus CollectGeometry(const FCustomNavGeometryRequest& Request,
	                                                FCustomNavGeometryCollector& Collector,
	                                                FCustomNavDiagnostics& Diagnostics) override
	{
		for (const FMySource& Source : Sources)
		{
			if (!Source.Bounds.Intersect(Request.WorldBounds)) { continue; }
			// Key must be identical in every provider that can see the same object.
			const FCustomNavSourceKey Key(TEXT("StaticMeshComponent"), Source.StableId, /*PartId*/ 0);
			Collector.AddChunk(Key, Source.Revision, Source.WorldVertices, Source.Indices /*, optional per-triangle areas */);
		}
		return ECustomNavCollectStatus::Success;   // Failed = "I could not provide what I own": the build fails visibly
	}
	virtual FString GetDebugName() const override { return TEXT("MyProvider"); }
};
```

Contract:
- `CollectGeometry` runs **on the game thread**, synchronously, once per build. It may read actors and components. Everything is **copied** into the collector, so no pointers to live data escape.
- **Units and space**: Unreal world space, centimeters, Z up.
- **Winding**: a walkable upward face has a +Z normal by the right-hand rule: `FVector::CrossProduct(B - A, C - A).Z > 0`. A face wound the other way is treated as facing down and is not walkable. It still blocks space as an obstacle.
- **Areas**: optional `TriangleAreas`, one per triangle. `CustomNavigation::Area::Null` (0) excludes a triangle from walking, but it still rasterizes as an obstacle. Values 1..63 are walkable area ids; the default is `Walkable` (63). Triangles steeper than `MaxSlopeDegrees` become Null automatically.
- **Keys and duplicates**: with two providers that see the same object, matching keys are resolved as follows:

  | Same key with... | Result |
  |---|---|
  | Same revision and payload | Kept once (Info). |
  | Different payload, different priority | The higher priority wins (Warning). |
  | Different payload, same priority | `SourceConflict` error, `CollectionFailed`. |

  Different keys are never deduplicated, so overlapping copies of the same object with different keys are both used.
- **Changes**: call `InvalidateGeometry(OldBounds)` and `InvalidateGeometry(NewBounds)`, or `InvalidateAll()`. Without this the subsystem never learns a mesh is out of date.
- **`ReportsGeometryChanges()`**: return `true` only if every change to your geometry is followed by such an invalidation. The default is `false`: the provider is still used, but every build that includes it gets the warning `ProviderChangesNotReported`, and its published mesh has `bDynamicCorrectnessUnsupported = true` (valid for static geometry only).
- A provider may call back into the subsystem from `CollectGeometry`, for example to invalidate. The subsystem re-checks its state afterwards. If the region's revision changed during collection, the collected data is dropped and collection runs again later.
- **Request**: `FCustomNavGeometryRequest` carries the region's `WorldBounds`, `AgentProfile` and `MaxSlopeDegrees` (from the region's settings), so a provider can decide which of its faces count as a walkable top. `KeepBounds` is `WorldBounds` plus the few cells of slack the build keeps: triangles and solid volumes entirely outside it are dropped by the build anyway, so a provider may leave them out of its chunks. It is invalid when the caller does not know it; then send whole sources.
- `AddChunkWithVolumes(Key, Revision, Vertices, Indices, TriangleAreas, SolidVolumes)` adds a chunk together with its solid volumes (see [Box provider](#box-provider) for what a volume does).
- `FCustomNavGeometryCollector` helpers: `AddBox` (12 triangles, outward winding, walkable top), `AddOrientedBox` (the same for a box with any transform, plus a solid volume, see [Box provider](#box-provider)) and `AddPlane` (an upward rectangle).

`FCustomNavHardcodedGeometryProvider` is a ready-made provider for tests and samples:
- Methods: `AddPlane`, `AddBox`, `AddTriangles`, `AddDefaultTestScene(Center, HalfSize)`, `Clear`, `SetFailCollection`, `SetReportsGeometryChanges` (default `true`).
- Each `Add*` returns a part id. Ids keep increasing after `Clear()`.
- After changing it while it is registered, call `InvalidateGeometry` or `InvalidateAll`.

## Box provider

`FCustomNavBoxGeometryProvider` turns explicitly registered `UBoxComponent`s into closed boxes: 8 corners from the real unscaled extent and the full component transform (location, rotation, non-uniform and mirroring scale), 12 triangles wound outward.

```cpp
#include "Geometry/CustomNavigationBoxGeometryProvider.h"

TSharedRef<FCustomNavBoxGeometryProvider> Boxes = MakeShared<FCustomNavBoxGeometryProvider>(TEXT("MyBoxes"));
Boxes->RegisterActor(SomeActor);          // every UBoxComponent of the actor
Boxes->RegisterBox(SomeBoxComponent);     // or one component
Boxes->SetReportsGeometryChanges(true);   // only if you really call GatherChanges after changes (below)
Subsystem->RegisterGeometryProvider(Boxes);

// After boxes were added, removed, moved, rotated, scaled or resized (or every tick: it is cheap):
TArray<FBox> Dirty;
if (Boxes->GatherChanges(Dirty) > 0)
{
	for (const FBox& Bounds : Dirty)
	{
		Subsystem->InvalidateGeometry(Bounds);
	}
}
```

- **Registration**: `RegisterBox`, `RegisterActor`, `UnregisterBox`, `UnregisterActor`, `Clear`, `IsRegistered`, `NumBoxes`, `GetRegisteredBoxes`. Registering `nullptr` or the same box twice returns `false`. Everything runs on the game thread; the provider holds weak pointers only.
- **Rebuild requests**: `GatherChanges` compares every box with the state it reported last time and returns the old and the new world bounds of each change, plus the last bounds of unregistered, destroyed or filtered-out boxes. Pass them all to `InvalidateGeometry`. `CollectGeometry` also records the state it captured as reported: if a box changed after the last `GatherChanges`, the old and new bounds are queued and returned by the next `GatherChanges`, so a region that does not contain the box any more is still rebuilt. The queue holds at most 256 bounds (a moved box queues two); beyond that it is merged into one bounding box. When a build captured a state newer than the last poll, the next `GatherChanges` returns it once more even if nothing moved since, which costs one extra rebuild. A negative `BoxExtent` component is used as its absolute value. After a world origin shift the provider moves its reported and queued bounds into the new frame instead of reporting every box as moved; the subsystem rebuilds every region anyway. Every invalidation bumps the region revision, so a build started before a change is discarded and can never be published over a newer one.
- **Collection** copies transforms and extents into the collector on the game thread; the worker never sees a component. Each box gets the key `{Domain, object identity of the component, 0}` (the object index and its serial number, so renaming a component keeps its key and a new component with an old name gets a new one) and a revision hashed from its transform, extent and area. Boxes outside the request bounds are skipped.
- **Invalid components** are skipped without an error: null, pending kill or being destroyed, not registered with the world (`UnregisterComponent`). Destroyed boxes are dropped from the list by the next `GatherChanges`.
- **Filter** (`FCustomNavBoxProviderFilter`, `SetFilter`): `bSkipWithoutCollision` (default on: a box with `NoCollision` is ignored), `bSkipHiddenInGame` (default off), `Area` (area id for all box triangles, default `Walkable`).
- **Solid volumes.** Recast only sees surfaces, so a closed box would leave a walkable island on the floor inside it. For a box with one axis vertical within numerical precision (any yaw, and 90° pitch or roll; a box tilted even by a fraction of a degree gets none), `AddOrientedBox` also records an `FCustomNavSolidVolume`: the box footprint as a vertical prism. After erosion the builder marks walkable spans inside it as null area (`rcMarkConvexPolyArea`), from one cell below the box bottom up to two cells below its top, so the floor inside is removed and the top stays walkable. A box with `Area` = `Null` (obstacle only) gets a volume with `bSolidTop`, and when it is tilted, a volume over the convex hull of its corners seen from above, from its lowest to its highest corner (this also blocks the space under its raised side): it is marked before erosion and up to one cell above its top, so its top is never walkable (Recast's low-hanging-obstacle filter would otherwise make a top within `AgentMaxClimb` walkable again) and the floor around it keeps `AgentRadius` clear, as around a wall. It is marked in every cell its footprint overlaps with positive area (the footprint clipped to the cell has a non-zero area), not with `rcMarkConvexPolyArea`, which tests only cell centres while the rasterized top covers every cell the box touches: otherwise a strip thinner than a cell, between two cell centres or centred on a cell boundary, would stay walkable. Cells that only share an edge or a corner with the footprint are left alone. When the snapshot is frozen every volume is clipped in double precision to the region plus four cells on each axis (`4 * CellSize` horizontally, `4 * CellHeight` vertically; footprint by Sutherland–Hodgman, height by clamping), because Recast turns the prism bounds into grid indices with unchecked float→int casts; a volume that does not reach the region is dropped. Triangles are clipped to the same bounds for the same reason (the rasterizer casts triangle bounds the same way): a triangle with a corner outside is cut against the six planes in double precision and appended as a fan with its own vertices and the same winding; slivers left by the cut are dropped silently, and the unused corners outside are clamped to the bounds. A malformed volume fails validation with `InvalidSolidVolume`.

### Debug drawing and the debug actor

`ACustomNavigationDebugActor` can use the box provider instead of (or together with) its hardcoded scene: add actors to `BoxSourceActors`, or call `RegisterBoxActor`, `UnregisterBoxActor`, `RegisterBoxComponent`, `UnregisterBoxComponent` from code or Blueprint. With `bAutoDetectBoxChanges` the actor polls the boxes every `BoxPollInterval` seconds (also in the editor viewport) and invalidates only the changed area. Blueprint writes to `bAutoDetectBoxChanges` and `BoxPollInterval` go through `SetAutoDetectBoxChanges` and `SetBoxPollInterval`, so polling starts, stops or changes its interval at once. Destroyed boxes registered with `RegisterBoxComponent` are dropped from the actor's list at the next refresh. When the actor has no boxes left it unregisters its box provider (which rebuilds the regions the boxes were in) and registers a new one when boxes come back, so an empty provider never adds `ProviderChangesNotReported` to builds while `bAutoDetectBoxChanges` is off. Boxes and actors from another world (for example another PIE instance) are ignored, and the actor's own build volume is never registered as a box. Drawing is toggled with the **Navigation** show flag (`P` in the editor, `show Navigation` in game) or permanently with `bAlwaysDraw` on its `DebugDraw` component.

`ACustomNavigationDemoBox` is a box component plus a cube mesh that follows its extent, tinted by `Color`. Use it to try things out; `SetBoxExtent` resizes both.

## Static mesh provider

`FCustomNavStaticMeshGeometryProvider` turns the **collision** (never the render geometry) of explicitly registered `UStaticMeshComponent`s into navigation geometry, with the full component transform (location, rotation, non-uniform and mirroring scale). The core plugin reads only the **complex** (per-polygon) collision and does not depend on the physics engine. Simple shapes (boxes, spheres, capsules, convex hulls) come from the opt-in [CustomNavigationChaos](#customnavigationchaos-simple-collision) plugin.

```cpp
#include "Geometry/CustomNavigationStaticMeshProviderFactories.h"

// The best registered backend: Chaos when that plugin is enabled, otherwise the core complex-collision provider.
TSharedRef<FCustomNavStaticMeshProviderBase> Meshes = FCustomNavStaticMeshProviderFactories::CreateProvider();
Meshes->RegisterActor(SomeActor);              // every supported UStaticMeshComponent of the actor
Meshes->RegisterComponent(SomeMeshComponent);  // or one component
Meshes->SetReportsGeometryChanges(true);       // only if you call GatherChanges after changes, as for boxes
Subsystem->RegisterGeometryProvider(Meshes);

// After components were added, removed, moved, rotated, scaled or got another mesh:
TArray<FBox> Dirty;
if (Meshes->GatherChanges(Dirty) > 0)
{
	for (const FBox& Bounds : Dirty)
	{
		Subsystem->InvalidateGeometry(Bounds);
	}
}
```

- **Registration and change tracking** work exactly like the [box provider](#box-provider): `RegisterComponent`, `RegisterActor`, `UnregisterComponent`, `UnregisterActor`, `Clear`, `IsRegistered`, `NumComponents`, `GetRegisteredComponents`, `GatherChanges`, weak pointers only, game thread only. `nullptr`, a component registered twice, an `UInstancedStaticMeshComponent` (collision per instance) and a `USplineMeshComponent` (collision deformed along the spline, which the mesh asset does not describe) are refused; `IsSupportedComponent` tells them apart. A change is a new transform, mesh, body setup, collision trace flag, rebuilt mesh or changed collision settings, filter area or collision source. A mesh that is still being built asynchronously is skipped until it finishes and then reported as a change.
- **Backends.** `FCustomNavStaticMeshProviderBase` owns registration, change tracking, caching and collection; a backend only implements `ExtractGeometry` for one component. Another module adds a backend by implementing `ICustomNavStaticMeshProviderFactory` (backend name, priority, `CreateProvider`) and calling `FCustomNavStaticMeshProviderFactories::Register` in `StartupModule` and `Unregister` in `ShutdownModule`. `CreateProvider` uses the registered factory with the highest priority and falls back to the core provider. The debug actor creates its provider this way.
- **Collection** runs on the game thread and copies world-space triangles (and solid volumes) into the collector, so the worker only ever sees the snapshot. Each component is one chunk with the key `{Domain, object identity of the component and the filter's area and collision source, 0}`. Default domains: `StaticMeshComponent` (core) and `StaticMeshComponentChaos` (Chaos). Output that is only the complex triangles of the asset (`ComplexOnly`, the core's `Default`, and the Chaos `Default` where the complex collision stands in: a body setup that uses complex as simple, or one with no enabled simple shape) is the same whichever backend reads it: it is keyed under the shared domain `StaticMeshComplex` with `ComplexOnly` as the collision source, and its revision and bounds leave out backend-only collision such as simple shapes. A core and a Chaos provider with the same area therefore deduplicate a component they both read as complex collision. Two providers with the same domain and filter that register the same component produce identical chunks, which the collector keeps once (Info `DuplicateSourceSkipped`), so an actor registered through more than one provider is not doubled. Providers with different filters (for example a walkable one and an obstacle-only one) contribute side by side instead of conflicting.
- **Collision source** (`FCustomNavStaticMeshProviderFilter::CollisionSource`, `ECustomNavMeshCollisionSource`):

  | Source | Core | CustomNavigationChaos |
  |---|---|---|
  | `Default` | Complex collision. A mesh whose trace flag is `CTF_UseSimpleAsComplex` adds `CollisionUnavailable` and nothing else. | Complex collision if the trace flag is `CTF_UseComplexAsSimple`, otherwise the simple shapes; a mesh without simple shapes falls back to complex collision (Info `CollisionUnavailable`). Like the engine navmesh. |
  | `SimpleOnly` | Not available: `CollisionUnavailable` warning, nothing added. | Simple shapes only. |
  | `ComplexOnly` | Complex collision. | Complex collision. |

- **Complex collision** is read without the physics engine, by the same `UStaticMesh::GetPhysicsTriMeshData` call the physics cooking makes, so the custom complex collision mesh (`ComplexCollisionMesh`), the collision LOD, per-section collision flags and `bMeshCollideAll` are honoured. The triangles are cached per mesh and shared by the components that use it, and rewound under a mirroring transform. They have **no inside**: a floor running through a closed complex mesh stays walkable inside it, just as with the engine navmesh. For obstacles that stand on a floor use a provider whose filter has `Area` = `Null` (obstacle only): its triangles are unwalkable, so its walls block the floor around them (with `AgentRadius` clear) and its top is not walkable. Only the authored triangles mark it; no volume is added, since a prism over the mesh's outline would also close the clear opening of an arch, a doorway or any other concave mesh. A floor enclosed by a closed mesh therefore stays as an island inside it that no agent outside can reach (Recast drops it when it is smaller than `MinRegionAreaCells`). For a solid inside, use the box provider or the simple shapes of CustomNavigationChaos, whose volumes follow the shape.
- **Cooked builds.** A cooked build has no editor data to read the triangles from. Add the **Custom Navigation Collision Data** asset user data (`UCustomNavMeshCollisionData`) to every mesh whose complex collision the navigation reads in a packaged game: it stores the triangles and refreshes itself whenever the mesh is saved or cooked. Without it a mesh is read live only when it has **Allow CPU Access**; otherwise it adds a `CollisionUnavailable` warning that names both options.
- **Missing collision** is a warning, not a failure: a component without a mesh, or whose mesh has none of the requested collision, adds `CollisionUnavailable` and contributes nothing; the build goes on. Null, destroyed, unregistered and filtered components are skipped silently, as for boxes.
- **Filter** (`SetFilter`): `bSkipWithoutCollision` (default on: a component with `NoCollision` is ignored, which also leaves out purely visual meshes), `bSkipHiddenInGame` (default off), `CollisionSource` (default `Default`), `Area` (area id for all triangles, default `Walkable`).
- **Bounds** for the request test and the change reports are the mesh bounds joined with the collision bounds, transformed by the component.
- **Cost per region.** A component's world-space geometry is extracted once per change and cached. A component that reaches past the region's `KeepBounds` sends only the triangles and solid volumes that touch it (with their areas), so a large floor is not copied whole into every small region or tile it crosses. The first crop of changed geometry reads all of its triangles once and keeps the bounds of every 64 consecutive ones; the crops after it only read the runs whose bounds touch `KeepBounds`. A floor of a million triangles split into 8 × 8 tiles takes about 10 ms for the first tile and under 1 ms for each of the others (development editor; `CustomNavigation.StaticMeshes.CropBaseline` logs the numbers). This relies on neighbouring triangles being close together in the index buffer, as they are in ordinary meshes. A mesh whose triangles are shuffled gives the same result but is read whole for every tile, and a moved or rebuilt component pays for its first crop again.

The debug actor uses the provider for `MeshSourceActors` and `RegisterMeshActor`, `UnregisterMeshActor`, `RegisterMeshComponent`, `UnregisterMeshComponent` (see [Debug actor reference](#debug-actor-reference)); `bAutoDetectBoxChanges` and `BoxPollInterval` drive the polling of meshes too, and the actor gives up its mesh provider when its last mesh goes, as for boxes.

### CustomNavigationChaos (simple collision)

`Extras/CustomNavigationChaos` is a separate, opt-in plugin with the Chaos-dependent code; the core plugin never links against it. Unreal stops looking for plugins below the first `.uplugin` it finds, so the companion inside this plugin's folder is not found on its own. Its descriptor sets `"EnabledByDefault": false`, so a visible copy stays off until the project lists it with `"Enabled": true`. Enable it and make it visible in one of two ways:

- **Core plugin under the project's `Plugins/`** (the usual case): copy or link `Extras/CustomNavigationChaos` into `Plugins/`, for example `New-Item -ItemType Junction -Path Plugins/CustomNavigationChaos -Target Plugins/CustomNavigationUnreal/Extras/CustomNavigationChaos`. `AdditionalPluginDirectories` does not work here: the editor drops any additional directory inside `Plugins/` (UnrealBuildTool still builds from it, so the build succeeds and the editor then fails to find the plugin).
- **Core plugin outside the project** (added through `AdditionalPluginDirectories`): add its `Extras` folder there as well.

```json
"Plugins": [{ "Name": "CustomNavigationChaos", "Enabled": true }],
"AdditionalPluginDirectories": ["../Shared/CustomNavigationUnreal/Extras"]
```

Its module registers `FCustomNavChaosStaticMeshProvider` (backend `Chaos`, priority 100) in `StartupModule`, so `CreateProvider` returns it from then on. It reads the simple shapes of the body setup: boxes, spheres, capsules (sphyls, 16 segments around) and convex hulls, scaled the way the physics engine scales them (a sphere keeps its smallest absolute scale, a capsule its largest radial one) and wound outward. Elements with `NoCollision` are skipped. Every simple shape is a closed convex solid and gets an `FCustomNavSolidVolume` with its outward planes, so a floor running through the shape is not walkable inside it, while the floor under a rounded or sloped bottom (a sphere, a capsule, a wedge) stays walkable outside the body. Its walkable top stays walkable; an obstacle-only shape gets a solid top. Tapered capsules and level sets are skipped with an `UnsupportedCollision` warning; the rest of the mesh is still used. The scaled shapes (tessellated spheres and capsules, convex hulls with their indices, all wound outward) are cached per body setup and scale, so components that share a mesh build them once; each component only rotates and moves them and builds their solid volumes. Editing the simple collision (element count, enabled elements, outline) changes the cache key.

`FCustomNavSolidVolume::Planes` is available to any provider: without planes a volume is the whole vertical prism over its footprint; with them it is the convex body they bound, tested per column of cells (`FCustomNavSolidTopMarker::MarkSurfaces`).

## Threads and lifetime

| Step | Thread | Touches |
|---|---|---|
| Request, invalidate, register, query | Game | Subsystem state |
| Path query (`FindPath`) | Game | The current published Detour navmesh (read only) and the subsystem's query object |
| Provider collection, snapshot build and validation | Game (inside the scheduler tick or `FlushPendingBuilds`) | Providers, world, then plain arrays |
| Recast and Detour build | Dedicated `CustomNavBuild` thread (`FRunnable`) | **Only** the snapshot, a cancellation flag and the world's completion queue. No UObjects, no subsystem, no providers. |
| Result handed over | Build thread | Pushes the result into the world's completion queue (lock-free `TQueue`). Nothing is posted to the game thread. |
| Completion: discard or publish, then broadcast `OnRegionBuildFinished` | Game (scheduler tick) | Subsystem state |

- **One build thread for all worlds.** `FCustomNavBuildThread` is created on the first build, runs jobs one after another in FIFO order (editor and PIE worlds share it), runs at below-normal priority and sleeps on an event while idle. Without multithreading support (`-nothreading`, some commandlets) jobs run inline.
- **One build runs at a time per world.** Other dirty regions wait in a bounded queue (see Scheduling). The scheduler is an `FTSTicker` that is armed only while there is pending work, a running job or an undrained result.
- **Results are polled, not called back.** Each tick, the subsystem first drains its completion queue, then starts the next pending region. Draining stops after `CustomNav.CompletionBudgetMs` (default 1 ms, `<= 0` = no limit) per world per tick, but at least one result is always applied, so the game thread never does more than that per frame and the queue always makes progress.
- **The worker owns its input.** The job holds a `TSharedPtr<const FCustomNavBuildSnapshot>` and releases it as soon as Recast finishes. Providers, actors and the world may change or die meanwhile.
- **Stale results are discarded.** A completion is dropped, and `DiscardedCompletions` is incremented, in any of these cases:
  - the world is closing, or the result belongs to another world lifetime;
  - the region was removed;
  - the request id does not match;
  - the revision is no longer desired;
  - the region was re-created, or its inputs (providers, bounds, settings) changed, after the build started, including when the result was already queued;
  - the world origin moved after the build started;
  - the build was cancelled.

  Only a result for the current revision is published.
- **Cancellation is cooperative.** It is checked between Recast stages, and once per row of cells while solid tops are marked, because that pass can cover the whole grid; a build cancelled there stops before erosion. No other stage is interrupted once started.
- **Teardown**: `Deinitialize` cancels jobs, stops the ticker, drops its reference to the completion queue and clears everything. A job that finishes later pushes into a queue only it still references, and the result is freed with the job, even if the subsystem was already garbage collected. Module shutdown stops the build thread and waits for the running job, because it executes this module's code; queued jobs are dropped unrun.
- The global Recast allocator and logging are not changed. Recast messages go to the build's diagnostics through a per-build `rcContext`.

The table and the rules above describe the world subsystem. Each [`FCustomNavRuntime`](#data-only-runtime) has its own two threads and shares none of it:

| Step | Thread | Touches |
|---|---|---|
| Submit, cancel, collect, `GetCurrentMesh` | Any | Request tables behind the runtime's lock; validation happens before it is taken |
| Snapshot, bake, tile assembly, publication | `CustomNavBuilder` | The submitted chunks and the region's tiles. The lock is only held to take a build and to publish it |
| Path search | `CustomNavQuery` | One published mesh (read only) and the worker's own query object |

Both workers are created with the runtime and sleep on an event while there is no work. `FCustomNavRuntime::Create` returns `nullptr` when the platform cannot create them, for example with `-nothreading`.

## Coordinates (snapshot and Recast space)

Recast is Y-up and expects counter-clockwise triangles seen from above. The snapshot converts as follows:

```
Origin   = WorldBounds.GetCenter()                     (subtracted in double precision, then stored as float)
Recast   = (UE.X - O.X, UE.Z - O.Z, UE.Y - O.Y)        // x, y(up), z
UE       = (R.x + O.X, R.z + O.Y, R.y + O.Z)
Triangle (A, B, C) in UE  ->  (A, C, B) in Recast       // swapping axes mirrors, so the winding is flipped back
```

This keeps float precision local, so a region millions of cm from the world origin still builds correctly (there is a test for it). Output meshes are converted back to Unreal world space:
- Polygons are counter-clockwise seen from +Z.
- Detail triangles have a +Z normal.
- `DetailTrianglePolys[i]` is the polygon that owns detail triangle `i`.

Build settings in centimeters are converted to Recast voxel units:

| Setting | Recast value |
|---|---|
| `AgentHeight` | `walkableHeight = ceil(AgentHeight / CellHeight)` |
| `AgentMaxClimb` | `walkableClimb = floor(AgentMaxClimb / CellHeight)` |
| `AgentRadius` | `walkableRadius = ceil(AgentRadius / CellSize)` |
| `MaxEdgeLength` | `maxEdgeLen = floor(MaxEdgeLength / CellSize)` |

`MaxSimplificationError` is in cells. `DetailSampleDistance` and `DetailSampleMaxError` are in cm. `DetailSampleDistance = 0` turns detail sampling off: each polygon is triangulated as is (the vendored Recast is patched here, upstream read out of bounds in this case).

Each horizontal grid axis is limited to **65535 cells** (`CustomNavigation::MaxGridAxisCells`): Recast stores polygon vertex coordinates as 16-bit values, so a wider axis would wrap geometry back toward the region origin. Validation rejects it with `GridTooLarge`, even when the total cell count fits `MaxGridCells`. The worker checks the grid size `rcCalcGridSize` returns from the float bounds again, because rounding can add a cell to an axis that validation (in double precision) accepted. The whole grid is limited to **2147483647 cells** (`CustomNavigation::MaxGridTotalCells`), because Recast indexes grid columns with a signed 32-bit int; this only matters when `MaxGridCells` is raised that far.

`walkableRadius` is limited to **127 cells**: Recast stores the erosion distance doubled in a byte, so 128 cells would wrap to 0 and erode nothing. Validation rejects a larger `AgentRadius / CellSize` with `InvalidSettings`; raise `CellSize` for very wide agents.

`walkableHeight` is limited to **255 cells** (`CustomNavigation::MaxWalkableHeightCells`): compact spans store the free space above them in a byte, so a taller agent never fits between two spans, no span connects to its neighbours and erosion removes the whole walkable area. Validation rejects a larger `AgentHeight / CellHeight` with `InvalidSettings`; raise `CellHeight` for very tall agents.

Some limits are only known after voxelization, so the worker checks them before Recast packs the data into bit fields without range checks:

| Limit | Constant | Why |
|---|---|---|
| 16777216 walkable spans per build | `MaxCompactSpans` | The offset of a column's first compact span is 24 bits wide. |
| 63 walkable spans stacked in one column | `MaxColumnSpans` | Neighbour links store the layer index in 6 bits, and 63 means "not connected". |
| 32767 watershed regions | `MaxWatershedRegions` | Higher ids carry Recast's tile border flag and are left out of the contours. |

Past any of them the outcome is `InvalidInput` with `OutputTooLarge`, instead of a corrupt mesh or one with silently missing parts. Increase `CellSize` or split the region.

**World origin shift.** On `FCoreDelegates::PostWorldOriginOffset` for its own world (or a direct `ApplyWorldOriginShift` call), the subsystem calls `ICustomNavGeometryProvider::ApplyWorldOriginShift(Offset)` once on every registered provider instance (also when it is registered under several handles), moves every region's bounds with the world, drops all published meshes (they are in the old frame), rebuilds every region and discards builds that started before the shift. `GetOriginGeneration()` counts the shifts. Providers that read live actor or component positions need nothing; providers that keep world-space geometry must translate it in that hook. The hardcoded provider does so, and the debug actor moves its cached test scene bounds and centre in `ApplyWorldOffset`. The hook runs after the region bounds have moved, so bounds a provider passes to `RequestRegionBuild` from it must already be in the new frame and are kept as they are; collection is held until every provider has been notified (a `FlushPendingBuilds` from the hook returns at once, the build starts on the next pass).

## Validation and diagnostics

Validation runs on the game thread before any worker is launched. Each failure yields `InvalidInput` with a specific code:

| Code | Cause |
|---|---|
| `InvalidSettings` | Cell size ≤ 0; agent height below 3 or above 255 cells; agent radius above 127 cells; climb ≥ height; slope outside 0..89; verts per polygon outside 3..6; detail sampling distance below 0.9 × cell size; and similar range checks. |
| `InvalidBounds` | The bounds are not set, or have zero size on some axis. |
| `GridTooLarge` | The XY cell count exceeds `MaxGridCells` or 2147483647, an axis exceeds 65535 cells, or the height exceeds 8191 cells. |
| `NonFiniteVertex` | A vertex is NaN or infinite. |
| `IndexOutOfRange` | An index is outside the vertex array. |
| `BadIndexCount` | The index count is not a multiple of 3. |
| `BadAreaCount` | The area array size does not match the triangle count. |
| `InvalidAreaId` | An area id is above 63. |
| `TooManyVertices`, `TooManyTriangles` | The input exceeds `MaxInputVertices` or `MaxInputTriangles`. |
| `InvalidSolidVolume` | A solid volume is malformed (too few footprint points, a non-finite value, or a top below its bottom). |

Not every problem fails validation:
- Degenerate triangles are dropped with a `DegenerateTriangleDropped` warning.
- Providers report collection problems that do not stop the build: `CollisionUnavailable` (a registered source has no usable collision) and `UnsupportedCollision` (collision elements of a kind the provider cannot convert were skipped).
- If nothing usable remains, the outcome is `NoGeometry`.
- Valid input can still exceed a Recast capacity limit once voxelized. The worker then returns `InvalidInput` with `OutputTooLarge` (see the capacity limits above).

`FCustomNavDiagnostics` holds at most 64 entries. Further entries are only counted (`DroppedCount`). Each entry carries severity, code, stage, message, source key and triangle index. On the worker, Recast warnings and errors arrive as `RecastLog` entries, tagged with the stage. Build results also carry `StageTimingsMs`.

## Debug actor reference

`ACustomNavigationDebugActor` properties:

| Property | Meaning |
|---|---|
| `BuildVolume` | Root box. The request bounds are its axis-aligned scaled extent; rotation is ignored. |
| `RegionId` | Empty means the actor's name. |
| `AgentProfile` | Agent profile part of the region key. |
| `Settings` | `FCustomNavBuildSettings` for the request. |
| `bUseHardcodedTestScene`, `TestSceneHalfSize` | Built-in test provider; a half size of 0 means 90 % of the volume. |
| `bBuildOnBeginPlay`, `bAutoRebuildInEditor` | When builds happen automatically: on BeginPlay in game worlds; in editor worlds on level load, placement, move and property change. An unchanged scene and an identical request start no new build. |
| `BoxSourceActors` | Actors whose `UBoxComponent`s are navigation geometry (the actor's own `BuildVolume` never is). |
| `BoxFilter` | `FCustomNavBoxProviderFilter` for those boxes. |
| `MeshSourceActors` | Actors whose `UStaticMeshComponent`s contribute their collision (instanced components are skipped). |
| `MeshFilter` | `FCustomNavStaticMeshProviderFilter` for those components. |
| `bAutoDetectBoxChanges`, `BoxPollInterval` | Poll the boxes and meshes and rebuild only the changed area; when off, changes are picked up by `BuildNavigation()` only. |
| `LastBuildSummary` | Result of the last finished build; tiled builds add rebuilt and reused tiles, collection, bake and assembly time. |
| `PathStart`, `PathGoal` | Path preview endpoints relative to the actor, with viewport widgets. |
| `PathProjectionExtent` | `ProjectionExtent` of the preview request, 1..100000 cm per component. |
| `LastPathStatus`, `LastPathSummary` | Result of the last preview query (status, revision, waypoint count, length). `GetLastPathResult()` returns the whole result. |

`PreviewPath()` and `ClearPathPreview()` turn the path preview on and off (buttons in the Details panel). See [Preview a path](#preview-a-path).

Each actor registers its test provider under its own domain (`DebugActor_<path>`, boxes under `DebugBoxes_<path>`, meshes under `DebugMeshes_<path>`), so several actors never conflict. `EndPlay` and `Destroyed` unregister the provider and remove the region.

`UCustomNavigationDebugComponent` can be used on its own: call `SetMesh(Mesh)`.
- Properties: `bDrawFill`, `bDrawPolygonEdges`, `bPreferDetailMesh`, `DrawOffsetZ`, `FillAlpha`, `EdgeColor`, `PathThickness`, `bAlwaysDraw`.
- Tiled meshes: `bDrawTileBounds` outlines each tile's core bounds in `RebuiltTileColor` or `ReusedTileColor`, and tiles passed to `SetPendingTiles` (the debug actor passes `DirtyTiles`) in `PendingTileColor`, twice as wide. `TileOutlineThickness` sets the width.
- `SetPath(FCustomNavDebugPath)` draws a route over the mesh (also without a mesh) until `ClearPath()`.
- Call `RefreshDrawing()` after changing them at runtime.

## Tests

Close the editor, build the editor target, then run:

```powershell
& "U:/Engines/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" "<Project>.uproject" "-ExecCmds=Automation RunTests CustomNavigation;Quit" "-testexit=Automation Test Queue Empty" -unattended -nullrhi -nopause -abslog="<log file>"
```

| Test | Covers |
|---|---|
| `CustomNavigation.Build.Coordinates` | Axis swap, round trip, winding after the rewind; a solid far taller than the region with 1000 cm × 1 cm cells is clipped to within four height cells of it; a floor 6·10⁹ cm long has every snapshot vertex within four cells of the region and still builds |
| `CustomNavigation.Build.Validation` | Every validation code, degenerate handling, bounded diagnostics |
| `CustomNavigation.Build.Collector` | Duplicate, priority and conflict rules |
| `CustomNavigation.Build.Limits` | Erosion radius 127 cells builds with real clearance, 128 is rejected; `DetailSampleDistance = 0` builds a detail mesh; an axis over 65535 cells is rejected even within the cell budget; an axis that float rounding turns into 65536 cells is rejected by the worker; a grid over 2147483647 cells is rejected; agent height 255 cells builds a connected mesh, 256 is rejected by validation and by the worker |
| `CustomNavigation.Build.Capacity` | 63 stacked floors build with the top floor present, 64 fail; two floors over a 2947 × 2947 grid exceed 16777216 walkable spans (needs about 350 MB); 33124 separate islands exceed 32767 regions. Each failure is `InvalidInput` with `OutputTooLarge` |
| `CustomNavigation.Build.Recast` | Plane area (erosion), CCW polygons, +Z detail mesh, far-from-origin build, downward, wall-only and null-area input, obstacle, default scene, cancellation, malformed snapshot |
| `CustomNavigation.Build.SolidTopCost` | Floor strips over a 1024 × 1024 grid with empty columns between them, under an obstacle-only volume wider than the region and a second one over cells the first already cleared: only the floor outside the footprint stays walkable; logs the time of the solid-volume stage |
| `CustomNavigation.Build.SolidTopMarker.Geometry` | Solid-top marking on a small grid: a strip thinner than a cell on a cell boundary clears both columns; a footprint on cell boundaries, a triangle and a footprint past the grid edge clear exactly the cells they overlap with positive area, none they only touch |
| `CustomNavigation.Build.SolidTopMarker.Spans` | Only spans within the height range are cleared, also two in one column; one marker serves a second, smaller footprint over cells already cleared; a cancelled build stops before the first row and reports it |
| `CustomNavigation.Build.SolidTopMarker.Cost` | A diamond over a 1024 × 1024 grid with every fourth row and column empty, then a rectangle over it: every floor cell matches an exact reference; logs the time of both |
| `CustomNavigation.Coordinator.Publish` | Pending, building and ready; request sharing; invalidation by bounds; stale access; mesh outliving the world |
| `CustomNavigation.Coordinator.StaleResult` | Result N discarded after a change, N+1 published, removed region not resurrected |
| `CustomNavigation.Coordinator.Teardown` | World destroyed during a build; the job runs after the subsystem is garbage collected |
| `CustomNavigation.Coordinator.Failures` | Invalid settings or geometry (no worker), provider failure and retry, duplicates and conflict, empty input |
| `CustomNavigation.Coordinator.Scheduling` | Debounce, max latency under constant changes, starvation guard (stale publish), pending limit with `Deferred`, provider without change reports, provider leaving during a protected build (result discarded), provider leaving after the result was queued (not published even under churn) |
| `CustomNavigation.Coordinator.ProviderReentry` | Provider that invalidates during collection (no loop), nested `FlushPendingBuilds`, region removed and re-created during its own collection, failure listener retrying synchronously (one attempt per pass) |
| `CustomNavigation.Coordinator.OriginShift` | Origin shift drops published meshes, discards an in-flight build, moves bounds and provider geometry (rebuilt mesh follows by the full offset, once for a provider registered twice), already-rebased bounds submitted from the shift callback kept exactly and collected only after the shift; other worlds ignored |
| `CustomNavigation.Coordinator.AsyncSmoke` | Real path: the job runs on the `CustomNavBuild` thread and the ticker applies the result |
| `CustomNavigation.Boxes.Geometry` | Box corners under rotation and non-uniform scale, outward winding (also with mirroring scale), solid volume for upright and side-lying boxes, none for tilted ones, including a box pitched by 0.8° |
| `CustomNavigation.Boxes.Provider` | Empty provider (`NoGeometry`), null and duplicate registration, change reports for add, move, resize, filter, unregister and destroy, collision filter, request bounds, unregistered and destroyed components, actor registration, source keys that survive a rename and differ for a new component with the old name, `UnregisterActor(nullptr)`, a negative extent, a world origin shift, `Clear` with more boxes than the change queue holds |
| `CustomNavigation.Boxes.Smoke` | Floor plus a 45° obstacle and a ×3 scaled platform through the full pipeline: no floor navmesh inside the boxes, floor walkable around them, walkable tops; moving, resizing, unregistering and destroying boxes; two quick moves publish only the latest position; moving a box out of the region and back without `GatherChanges` in between still rebuilds both places |
| `CustomNavigation.Boxes.ShallowRamp` | A long box pitched by 0.8° (no solid volume) still produces a walkable navmesh on its top surface |
| `CustomNavigation.Boxes.ObstacleOnly` | A broad 30 cm obstacle-only box (`Area` = `Null`, lower than the step height) has no walkable top, blocks the floor inside and within `AgentRadius` of it, and leaves the floor around walkable; the same for an obstacle-only box pitched by 3°; a box 2·10¹² cm tall is clipped before Recast and still blocks the floor inside it; a 5 cm obstacle-only strip placed between two cell centres and a 0.01 cm strip centred on a cell boundary block the floor |
| `CustomNavigation.Boxes.DebugActorProvider` | The debug actor (auto-detect off) unregisters its box provider when its last box is removed, so the next build has no `ProviderChangesNotReported` warning, and registers it again for a new box |
| `CustomNavigation.Build.SolidTopMarker.Surfaces` | Convex solids with height surfaces on a small heightfield: sloped lower and upper surfaces clear exactly the columns they pass under or over the floor, a flat top and a raised bottom with and without `TopOffset` / `BottomPadding`, a strip thinner than a cell cleared only with `bCoverPartialCells` |
| `CustomNavigation.Build.ObstacleArch` | Full build of a floor with an obstacle-only arch from authored triangles (two supports, a lintel above agent height): both supports block the floor, the opening under the lintel stays walkable; a prism over the arch's outline closes it |
| `CustomNavigation.Build.SolidVolumePlanes` | Full build: the floor under a sphere bounded by planes stays walkable outside the sphere and is removed inside it, while the same outline as a prism removes it; the floor under a wedge overhang stays walkable, under the same box it is removed |
| `CustomNavigation.StaticMeshes.Geometry` | Core (complex) provider on engine basic shapes: cube triangles under rotation, non-uniform and mirroring scale (every corner, outward winding, no volume), top facing +Z at the scaled height; sphere and cylinder outward and within their bounds; obstacle-only cube with null areas and no volume; `SimpleOnly` and a simple-as-complex mesh report `CollisionUnavailable` and add nothing |
| `CustomNavigation.StaticMeshes.TriangleSource` | A mesh without triangles reports `CollisionUnavailable`; the complex collision mesh override is read in place of the mesh; in a simulated cooked build baked triangles are read and transformed, and a mesh without them reports the missing Custom Navigation Collision Data |
| `CustomNavigation.StaticMeshes.Provider` | Null and duplicate registration, change reports for add, move, rotate, scale, filter and mesh swap, request bounds, a component without mesh (`CollisionUnavailable`, collection still succeeds), instanced components refused, one chunk and no conflict for a component seen by two identical providers (`DuplicateSourceSkipped`), two chunks and no conflict for a walkable and an obstacle-only provider, unregistered and destroyed components, actor registration, origin shift, `Clear` |
| `CustomNavigation.StaticMeshes.Smoke` | Floor (a scaled cube), a tower and a ×6 scaled platform (walkable provider), a 45° cube obstacle and a scaled cylinder pillar (obstacle-only provider) through the full pipeline: no floor navmesh at the obstacles' walls, no walkable obstacle top, floor walkable around them, walkable tower and platform tops; moving, rotating and scaling the obstacle, unregistering it and destroying the platform's actor update the navmesh |
| `CustomNavigation.StaticMeshes.CropToRegion` | A slab-shaped cube collected with no `KeepBounds` and with bounds around it sends all its triangles; a small region in one corner gets only the triangles touching it, only their vertices and one area per triangle, with no solid volume from complex collision; a region far away gets no chunk |
| `CustomNavigation.StaticMeshes.TriangleBlocks` | The bounds kept for every 64 triangles never hide a triangle that touches a box (terrain, shuffled triangles, a mesh smaller than one run, non-finite corners); every triangle is in one run; a tile of an ordered terrain needs at most a tenth of the runs |
| `CustomNavigation.StaticMeshes.CropMatchesFullScan` | 100 random regions per mesh get exactly the triangles, areas and vertex order that testing every triangle gives: terrain, terrain with areas, shuffled triangles, a few triangles |
| `CustomNavigation.StaticMeshes.CropFollowsChanges` | The same comparison after moving, rotating, mirroring and scaling the component and after swapping its mesh; a mesh with an index out of range is sent whole, so the build reports it |
| `CustomNavigation.StaticMeshes.CropBaseline` | A terrain of a million triangles is collected for 8 × 8 tiles; logs the time of the whole mesh, the first tile and the others (no limit is enforced) |
| `CustomNavigation.StaticMeshes.DebugActor` | The debug actor adds one mesh provider for a mesh actor and a runtime component, builds a region with a walkable floor and a walkable block top, and releases the provider when the last mesh goes |
| `CustomNavigation.Chaos.Factory` | (CustomNavigationChaos) The Chaos backend is registered and preferred; `CreateProvider` returns a provider with its domain |
| `CustomNavigation.Chaos.SimpleShapes` | (CustomNavigationChaos) Cube box collision under rotation, non-uniform and mirroring scale with one solid volume, volume height and footprint of an upright scaled cube; sphere and cylinder outward, within their bounds, one volume each; a non-uniformly scaled sphere and capsule match `GetFinalScaled` |
| `CustomNavigation.Chaos.SharedShapes` | (CustomNavigationChaos) Three cubes sharing a mesh, two at the same scale: each chunk has its own corners, outward winding and one solid volume |
| `CustomNavigation.Chaos.LiveBodies` | (CustomNavigationChaos) An offset sphere scaled (4, 1, 1) and a rotated, offset capsule scaled (1, 3, 2) against their live physics bodies: exported centre and extent match the body bounds, and the body contains a point 2 cm inside the exported surface and misses one 2 cm outside it along each axis |
| `CustomNavigation.Chaos.CrossProviderDedup` | (CustomNavigationChaos) A component registered with the core and the Chaos provider: `ComplexOnly` in both, the core's `Default` with the Chaos `ComplexOnly`, and `Default` in both on a mesh without simple shapes (the Chaos complex fallback), give one chunk under `StaticMeshComplex` (`DuplicateSourceSkipped`, no conflict); the Chaos simple box next to the core complex triangles, and the same triangles with a different area, give two chunks without a conflict |
| `CustomNavigation.Chaos.CollisionSource` | (CustomNavigationChaos) A box next to a tapered capsule (`UnsupportedCollision`, box kept); a tapered capsule alone with no complex triangles adds nothing and reports both `UnsupportedCollision` and `CollisionUnavailable`; complex as simple reads the complex triangles; `SimpleOnly` without shapes reports `CollisionUnavailable` |
| `CustomNavigation.Chaos.CollisionModeDiagnostics` | (CustomNavigationChaos) Switching from `Default` fallback to `ComplexOnly` clears the fallback message and switching back restores it. Both modes use the same chunk key and revision |
| `CustomNavigation.Path.Route` | Default scene built through the providers: the published mesh has a Detour navmesh, the straight line crosses a block, the complete route goes around it and reports the mesh revision |
| `CustomNavigation.Path.Projection` | A region far from the world origin: endpoints lifted above the floor are `StartOffMesh`, `GoalOffMesh` (start first when both are), and project onto the floor with a taller extent |
| `CustomNavigation.Path.InvalidInput` | Missing region id, NaN start, goal and extent, zero, negative and too large extents, search nodes and buffers out of range: all `InvalidInput` with revision 0; the largest allowed extent still gives a complete route |
| `CustomNavigation.Path.Partial` | Two floors with a gap: `Partial`, the route stays on the start floor and ends at its edge facing the goal |
| `CustomNavigation.Path.Limits` | Too few search nodes (after a query with more), a corridor or waypoint buffer too small: `QueryLimitExceeded` without waypoints; a waypoint buffer that holds exactly the route is enough |
| `CustomNavigation.Path.DetailModes` | `bBuildDetailMesh` on and off: both meshes give a complete route around the block with their own revision |
| `CustomNavigation.Path.Selection` | Regions and agent profiles are searched separately (a wide agent cannot start where a small one can), missing region or profile is `MeshUnavailable`, the reported revision follows rebuilds of one profile only |
| `CustomNavigation.Path.Publication` | A pending replacement, a running build and a discarded obsolete result are `MeshUnavailable`; the replacement is searched once published and avoids the new wall; after a world origin shift (also one during a build) nothing is searchable until the region is rebuilt in the new frame |
| `CustomNavigation.Path.DebugPreview` | Debug actor preview with the default endpoints: `MeshUnavailable` before the first build with only the endpoints drawn, a complete route around the block once published, `GoalOffMesh` for a lifted goal, refreshed with the new revision after a rebuild, nothing drawn after `ClearPathPreview` even across rebuilds |
| `CustomNavigation.Tiles.Grid` | Core and input bounds, grid order, snapshot frames and clip bounds of the four tiles of a 2 × 2 region; which tiles an interior, border, seam, corner and outside edit marks; misaligned, empty, flat and non-finite bounds, tile sizes out of range, bad cell sizes, a padded tile over `MaxGridCells`, too many tiles and a region too wide are refused with `InvalidTileGrid`; a misaligned request fails without a Recast job |
| `CustomNavigation.Tiles.PointToTile` | Points just below, on and just above every tile edge of a 2 × 2 grid, on each axis, at the origin and translated: the exact index, and no tile below the minimum or on the outer maximum |
| `CustomNavigation.Tiles.PointRefused` | Points that are not finite on any axis, or too far for an integer coordinate, have no tile |
| `CustomNavigation.Tiles.PointRoundedEdges` | A translated 16 × 16 grid with an inexact tile width: each core's minimum corner belongs to that core and the next smaller value to the one before, also where a plain floor picks the neighbour |
| `CustomNavigation.Tiles.SeamCrossing` | A floor over a 2 × 2 region at the origin and translated: four tiles with polygons inside their cores, one revision, complete routes in both directions across the X seam, the Y seam and the corner |
| `CustomNavigation.Tiles.SeamClimb` | A step along the X or Y seam, up or down: 70 cm (above `AgentMaxClimb`, below twice as much) gives a `Partial` route and 30 cm a complete one, in the tiled build as in the single-region build |
| `CustomNavigation.Tiles.SeamRamp` | A ramp that rises along the seam is entered from the floor beside it only where the step is climbable, as in the single-region build |
| `CustomNavigation.Tiles.SeamHills` | Hills that continue across the seam: straight routes cross it along its whole length |
| `CustomNavigation.Tiles.SeamManyLinks` | Ten strips with their own area ids against one plain tile: every strip is linked in both directions and the routes are straight |
| `CustomNavigation.Tiles.SeamObstacle` | A wall moved onto the X seam with old and new bounds reported: both tiles beside the seam and only they rebuild, the route is `MeshUnavailable` until the batch publishes and then goes around the wall |
| `CustomNavigation.Tiles.OuterBoundary` | A floor larger than the region: the published mesh stops at the region edge, routes near the corners are complete, a start outside is `StartOffMesh`, and an edit inside the clip slack just outside the region rebuilds the outer tile |
| `CustomNavigation.Tiles.InteriorEdit` | An edit inside one tile rebuilds only that tile and keeps the others' source revisions; an edit near a seam rebuilds both neighbours; an edit at the corner rebuilds all four |
| `CustomNavigation.Tiles.RemovedCrossing` | Removing the only bridge across a seam rebuilds the two tiles under it and turns the routes in both directions into `Partial` routes that stop on their own island |
| `CustomNavigation.Tiles.EmptyTile` | Removing all geometry of one tile publishes it as an empty tile (no polygons, no data): goals there are `GoalOffMesh`, routes between the other tiles stay complete |
| `CustomNavigation.Tiles.Superseded` | An edit that arrives after one tile of a batch was baked: nothing publishes in between, one publication carries both edits; a stale tile result and a result for an edited running tile are discarded |
| `CustomNavigation.Tiles.BakeOrder` | The tile changed earlier bakes first, against the grid order; a tile that lost its result to a change goes after one that did not |
| `CustomNavigation.Tiles.Churn` | 10 simulated seconds of edits at 60 FPS (one tile or the corner of four every frame, a seam every 133 ms, the corner every 167 ms): a mesh at least every 1.25 s, reported as stale for edits in every frame, and a current mesh once the edits stop |
| `CustomNavigation.Tiles.ChurnFirstBuild` | The first build of 8 × 8 tiles publishes within 2.5 s although its first or last tile changes every frame |
| `CustomNavigation.Tiles.ChurnCurrentOnly` | `bPublishStaleUnderChurn` off: no stale mesh, about one attempt per `MaxLatencySeconds`, a current mesh once the edits stop |
| `CustomNavigation.Tiles.FrozenRevision` | An obstacle that moves every frame: every stale mesh equals a clean build of the obstacle's place at the revision the mesh reports |
| `CustomNavigation.Tiles.FrozenBatch` | Later edits drop no tile of a frozen batch and wait for the next one; new bounds drop the frozen batch |
| `CustomNavigation.Tiles.FrozenFailure` | A collection failure while freezing keeps the last mesh, and the region publishes again under the same edits; a region left without geometry reports `NoGeometry` without launching jobs |
| `CustomNavigation.Tiles.FailedBatch` | A collection failure after one tile was baked publishes nothing, keeps the last mesh as stale and its tiles dirty; an identical request retries them and publishes |
| `CustomNavigation.Tiles.RemoveRecreate` | A tile job that outlives a removed or re-created region is discarded; the re-created region builds from scratch |
| `CustomNavigation.Tiles.OriginShift` | A world origin shift during a tile job discards it, keeps tile coordinates and rebuilds every tile in the shifted frame, where routes avoid the shifted wall |
| `CustomNavigation.Tiles.Baseline` | The same scene and edit built as one region and as 2 × 2 tiles: equal route length and area within 10 %; logs build and edit jobs and times, stage times, rebuilt tiles and memory |
| `CustomNavigation.Tiles.AsyncWorker` | The default executor and ticker bake and publish all four tiles; routes cross both seams |
| `CustomNavigation.Runtime.WithoutGameThread` | The whole life of a runtime on a background thread while the game thread is blocked: build four tiles, find a route over both seams, rebuild the one tile an obstacle touches, find the route around it, shut down; no worker step runs on the game thread |
| `CustomNavigation.Runtime.HeldRebuild` | While a bake is held, another region still answers queries, the changed one is `MeshUnavailable`, and a route finished before the change but collected after it is not returned |
| `CustomNavigation.Runtime.RunningQuery` | A region is rebuilt while a query on it runs: the route of the old revision comes back as `MeshUnavailable`, and a query that was still queued uses the new one |
| `CustomNavigation.Runtime.Superseded` | An update during a rebuild: the first one ends as `Superseded`, nothing is published in between, the running bake of another tile is kept, and the one mesh equals a build from scratch |
| `CustomNavigation.Runtime.RunningBakeReplaced` | A change of the tile being baked cuts the bake short and bakes it again |
| `CustomNavigation.Runtime.FailedTile` | Broken geometry in one tile publishes nothing; the next update names only that tile and also brings the other change of the failed build |
| `CustomNavigation.Runtime.RemoveRegion` | Removing a region ends its build and queries; a region re-created under the same key does not answer queries of the old one |
| `CustomNavigation.Runtime.CoordinateFrame` | A region submitted in another frame replaces the old one; updates and queries in the old frame are refused or `MeshUnavailable` |
| `CustomNavigation.Runtime.PathBurst` | 10,000 queries with nobody collecting: the request limit holds after every one, the rest is `QueueFull`, every handle has one result |
| `CustomNavigation.Runtime.PathMemory` | The same burst against the waypoint limit, with finished routes left uncollected |
| `CustomNavigation.Runtime.BuildBurst` | 10,000 submissions for one region against the build limit: the last accepted one is published, the others end as `Superseded` |
| `CustomNavigation.Runtime.GeometryLimit`, `.RegionLimit` | A submission over the geometry or region limit is refused and accepted once there is room; geometry that can never fit is `InvalidInput` |
| `CustomNavigation.Runtime.CancelPath` | Queued and running queries end as `Cancelled` before the worker moves on |
| `CustomNavigation.Runtime.CancelReuse` | While the worker is held, queries are cancelled, collected and submitted again for several rounds: the freed places are accepted at once, the limit still holds, and only the kept queries run, in order |
| `CustomNavigation.Runtime.CollectMany` | One call for 2,000 handles, finished, unfinished and unknown ones mixed: one result each, and the unfinished ones remain in order |
| `CustomNavigation.Runtime.ReplacedChunk` | A large chunk is replaced three times by one in another tile next to a large chunk that stays: every mesh equals a build from scratch |
| `CustomNavigation.Runtime.CancelBuild`, `.CancelQueuedBuild` | A build cancelled during a bake or before it started publishes nothing, and the next update bakes its tiles too |
| `CustomNavigation.Runtime.ShutdownIdle` | Sleeping workers end; later submissions are `ShutDown`, finished results can still be collected |
| `CustomNavigation.Runtime.ShutdownSaturated` | Both queues full and both workers busy: every request ends as `Cancelled` before the workers do |
| `CustomNavigation.Runtime.ShutdownRunningBake` | A shutdown during the last bake of a region cancels it, and nothing is published |
| `CustomNavigation.Runtime.ShutdownAnytime` | 40 builds shut down after different delays: each has exactly one result |
| `CustomNavigation.Runtime.Concurrency` | Three threads send 6,000 queries while one of two regions is rebuilt 100 times: one result each, no route older than a mesh seen before, and the other region answers every query |
| `CustomNavigation.Runtime.Config`, `.InvalidRegion`, `.InvalidUpdate`, `.InvalidPath` | Limits that are not positive and malformed submissions are refused and leave nothing behind |
| `CustomNavigation.Runtime.NoEffect` | Handles of the other kind and updates that touch no tile |
| `CustomNavigation.Runtime.TileNeighborOrder` | The four tiles of a streaming region loaded in grid order, unloaded, then loaded in reverse order: both meshes equal a build from scratch, the route over both seams is the same, a reload gets a new generation, and nothing is held while every tile is unloaded |
| `CustomNavigation.Runtime.TileDuplicate` | A duplicate load during the held bake joins it and a load with other input is `InvalidInput`: one bake, one `Success` per handle on the same revision; a later duplicate load or update completes at once and keeps the mesh |
| `CustomNavigation.Runtime.TileInvalidLifecycle` | Update of an unloaded tile (`UnknownTile`), unload of one (accepted, keeps the mesh), other generations (`StaleRevision`), tiles outside the grid, unknown regions and frames, tile requests for a full region and `SubmitUpdate` for a streaming one: each has its answer, and neither mesh changes |
| `CustomNavigation.Runtime.TileWithdraw` | A cancelled load is withdrawn and the region publishes without it; an update supersedes a held load; replacing or removing the region ends a held load as `Superseded` or `Cancelled`, and the geometry is freed |
| `CustomNavigation.Runtime.TileStopRace` | A shutdown between preparing a tile load and admitting it: the load is `ShutDown` without a handle, the held one ends as `Cancelled` exactly once, and later tile requests are `ShutDown` |
| `CustomNavigation.Runtime.TileOwnership` | A background thread streams four tiles with input it drops at once, finds a route and unloads them while the game thread is blocked: every tile is baked once, the input lives while loaded and is freed after the unload |
| `CustomNavigation.Runtime.TileModeSwitch` | A streaming region submitted again frees the geometry of its loaded tiles with no later tile request; a full submission supersedes a held load and equals a build from scratch; a streaming submission after it drops the mesh and publishes only the tile loaded next |
| `CustomNavigation.Runtime.TileResidencyModeSwitch` | Switches between caller-driven residency and streaming, rejects incompatible mode selections, and checks retained native mesh accounting and tile metadata across the switch |
| `CustomNavigation.Runtime.TileReplaceDuringAdmission` | Replaces the grid while a tile load prepares geometry; the old request returns `UnknownRegion` without a handle and valid input for the replacement still loads |
| `CustomNavigation.Runtime.TilePendingUnloadGeneration` | Rejects a stale generation joining a pending unload, preserves duplicate requests for the matching generation, and restores a reloaded tile when its only valid unload is cancelled |
| `CustomNavigation.Runtime.ResolveTile` | Tile centres resolve to their full key; another frame, an unknown region and a runtime that is shut down are `UnknownRegion`, a point that is not finite is `InvalidPoint` and the outer maximum `OutsideGrid`; a load with an unresolved key is refused |
| `CustomNavigation.Runtime.TileStackedFloors` | A floor and a deck over one streaming tile resolve to one key; projections find each at its height after the load and again after an unload and reload, and neither in between |
| `CustomNavigation.Runtime.TileFrameReplacement` | A load held while the region moves to another frame and grid ends as `Superseded`; old keys fail, the new grid publishes only its own tile, and returning to the original frame does not revive old keys |
| `CustomNavigation.Runtime.TileFrameReuse` | Same-frame replacement supersedes held work and refuses old load, update and unload keys; identical coordinates have distinct grid identities and removal/recreation cannot revive them |
| `CustomNavigation.Runtime.TilePublicationReplacement` | Holds an assembled old mesh at the publication guard, replaces its grid, then verifies that only the replacement tile is published |
| `CustomNavigation.Tiles.PointCorePartition` | Adjacent core edges agree exactly and the representable points below, on and above each seam resolve to the owning tile |
| `CustomNavigation.Tiles.PointAlignedTolerance` | Both signs of accepted region-size misalignment use the submitted half-open outer maximum |
| `CustomNavigation.Tiles.CollapsedCore` | A translated grid with indistinguishable adjacent double-precision edges is refused |
| `CustomNavigation.Tiles.DistinctCorePrecision` | Both axes reject distinct but misaligned core, raster or clip padding at extreme translations; a representable translated grid still resolves seams |
| `CustomNavigation.Runtime.TileRuntimeReplacement` | A shutdown and new runtime can repeat local revisions and generations; old load, update and unload keys cannot address the new runtime's grid |
| `CustomNavigation.Runtime.TileExpectedGrid` | A delayed point lookup against a captured grid refuses a same-frame replacement; fresh and latest lookups remain usable through publication |
| `CustomNavigation.Runtime.TileFailedBuild` | A load with a malformed chunk fails with `TileBuildFailed` and publishes nothing; a duplicate bakes the failed tile again and fails too; an update with good input publishes the tile |
| `CustomNavigation.Runtime.TileLimits` | Tile loads and no-op unloads over `MaxBuildRequests` are `QueueFull` and hold no geometry, a load that can never fit is `InvalidInput` with `SubmissionTooLarge`, and the build and tile collectors drop each other's handles without taking their results |
| `CustomNavigation.TileGeometry.SeamlessPlane` | The declared floor of an unloaded neighbour: the seam equals that of a tile given the whole plane, the mesh names both contributors, the tile cache counts the contributor metadata, and the neighbour is not queryable |
| `CustomNavigation.TileGeometry.EmptyVersusMissing` | A neighbour declared empty erodes the seam; withdrawn, it leaves the tile `Pending` and its requests `MissingInput` |
| `CustomNavigation.TileGeometry.Unload` | Two resident tiles, one unloaded, the other baked again: it keeps its padding, and the unloaded one no longer projects |
| `CustomNavigation.TileGeometry.Withdraw`, `.WithdrawDuringBake` | Input the caller dropped lives while declared; a withdrawal, also during a held bake, takes the dependent tile out of the navmesh and frees the input |
| `CustomNavigation.TileGeometry.Overhang` | Geometry that reaches a tile beyond its neighbours is baked in and named as a contributor, and the tile stays resident after its withdrawal |
| `CustomNavigation.TileGeometry.Corner` | In a 2 x 2 grid a tile waits for its diagonal neighbour too, and bakes geometry that only this neighbour declares |
| `CustomNavigation.TileGeometry.ChunkCulling` | Only the chunks that reach a tile are baked into it: a broken chunk of the neighbour out of reach does not fail it |
| `CustomNavigation.TileGeometry.Ending` | A waiting declaration ends exactly once when its region is submitted again or removed or the runtime shuts down, and its input is freed |
| `CustomNavigation.TileGeometry.Arrival` | A tile loaded before its input names what is missing and publishes by itself after the last declaration, with its first generation; until then declarations leave the mesh of other tiles current; emptied input makes it `ResidentEmpty` |
| `CustomNavigation.TileGeometry.Refusal` | Old input revisions, malformed requests, coordinates outside the grid, another frame, unknown selector values, vertex-only input and a registry load with its own chunks are refused and change nothing |
| `CustomNavigation.TileGeometry.Budget` | Bounds allocations count with geometry before measurement, prevent a declaration over the live or total budget, and are released with withdrawal, removal or replacement during preparation |
| `CustomNavigation.TileGeometry.ContributorMemory` | Nested contributor arrays count toward mesh allocation size |
| `CustomNavigation.TileGeometry.Replace` | A newer declaration supersedes a waiting one; a cancelled one stays declared; declaring the same emptiness again keeps revision and mesh |
| `CustomNavigation.TileGeometry.SourceSwitch` | Declarations do not touch a tile with its own geometry; an update moves it to the declared one |
| `CustomNavigation.Publication.Reload` | A finished build held before publication while its tile is unloaded and loaded again with the same input: the new load is published, and the old build is refused when replayed |
| `CustomNavigation.Publication.Unload` | A late build with an unloaded tile does not bring the tile back |
| `CustomNavigation.Publication.RepeatedInputRevision` | Other geometry under an `InputRevision` that was used before: the older build is still refused |
| `CustomNavigation.Publication.TileSet` | A build whose tiles are all current is refused once the region has one more tile |
| `CustomNavigation.Publication.Grid` | A late build is refused after its region was submitted again |
| `CustomNavigation.Publication.BakedTile` | A finished bake held before it is kept: used when another tile changes, made again when its own padding does |
| `CustomNavigation.Publication.PaddingEdit` | An edit of padding geometry refuses the finished build; one publication completes both changes |
| `CustomNavigation.Publication.Token` | A bake names its grid, load, tile revision and the input revisions it read |
| `CustomNavigation.Publication.NewContributor` | A new declaration that reaches the tile from a coordinate the bake did not read refuses the finished build |
| `CustomNavigation.Publication.UnrelatedInput` | A declaration that reaches no tile completes at once and leaves the held build valid, with no extra bake |
| `CustomNavigation.Publication.CallerDriven` | The same refusals for a region with `SubmitTileResidency`: changed padding, and a tile loaded again |
| `CustomNavigation.Publication.Cancel` | Cancelling while the finished build is held gives one `Cancelled` result and frees the build |
| `CustomNavigation.Publication.Failure` | A failed bake of current input reports its diagnostics once; a failed bake of replaced input ends as `Superseded` without them |
| `CustomNavigation.Runtime.Projection.StackedFloors` | A deck over the floor: a box around either one finds it, and a box tall enough for both finds the nearer one, always inside the box |
| `CustomNavigation.Runtime.Projection.SeamBox` | A box across the seam to a raised tile finds the raised surface beyond the seam; a box that stops short of the seam finds `NoSurface` |
| `CustomNavigation.Runtime.Projection.AreaFilter` | `MeshUnavailable` before the region exists; a point on an area strip finds the strip, `NoSurface` with the strip excluded, and the walkable floor beside it with a wider box; a point far above the floor is `NoSurface` |
| `CustomNavigation.Runtime.Raycast.OpenSeam` | Clear traces across the X seam and across both seams end below the target in another tile; starting from the reported start polygon gives the same polygons |
| `CustomNavigation.Runtime.Raycast.BlockedSeam` | A trace toward a raised tile stops before the seam, with a fraction that matches the location and a normal toward the start |
| `CustomNavigation.Runtime.Raycast.FilteredArea` | An excluded area strip beyond the seam stops the trace at its edge; a start on the strip is `NoSurface`, and the strip's polygon as start is `InvalidStart` |
| `CustomNavigation.Runtime.Raycast.InvalidStart` | Start polygons of another revision, unknown or wider than 32 bits are `InvalidStart`; a start off the navmesh is `NoSurface`; one polygon is too few for a trace across a seam (`QueryLimitExceeded`) |
| `CustomNavigation.Runtime.Raycast.StartPolygon` | 64 locations just past the diagonal edge of a triangular floor, each with the nearest polygon as start: the trace starts on that edge and runs outward (blocked at once) and inward (clear). Without `closestPointInsidePoly` some outward traces failed |
| `CustomNavigation.Runtime.Reachability.Tiles` | A search crosses both connected seams, never reaches the raised tile, and from the raised tile stays on it; costs rise from 0 at the start and stay within the budget; a small budget returns fewer polygons and a budget of 0 only the start |
| `CustomNavigation.Runtime.Reachability.WeightedArea` | A costly area strip makes every polygon beyond it dearer by at least half its crossing; an excluded strip is not entered and nothing beyond it is reached |
| `CustomNavigation.Runtime.Reachability.Truncation` | `OutputLimit` with exactly `MaxPolygons` polygons, and `SearchLimit` with `MaxSearchNodes` at half the polygons of the full search (at least the minimum); both return the first polygons of the full search, in its order and with its costs |
| `CustomNavigation.Runtime.Reachability.StartPolygon` | A search from the start polygon finds what the search from its location finds, also with the location far off the polygon; a polygon of another revision is `InvalidStart` |
| `CustomNavigation.Runtime.SpatialQueries.StaleResults` | Finished results of all three kinds collected after a rebuild, a search that ran on the replaced revision, and a raycast collected after the region was removed are `MeshUnavailable` without revision or polygons |
| `CustomNavigation.Runtime.SpatialQueries.SharedLimits` | Projections, raycasts and paths share the request limit; a search reserves its output, so a second one is `QueueFull` and one that can never fit is `InvalidInput` |
| `CustomNavigation.Runtime.SpatialQueries.Cancel` | Queued and running spatial queries end as `Cancelled` while the worker is held; the path, raycast, reachability and build collectors each drop a projection handle and leave its result to `CollectProjections` |
| `CustomNavigation.Runtime.SpatialQueries.InvalidInput` | Malformed projections, raycasts and searches (key, NaN, boxes, limits, budget, area costs) are refused; queries in another frame are `MeshUnavailable` |
| `CustomNavigation.Runtime.SpatialQueries.OutOfRange` | A projection point, raycast end or search start beyond float range from the origin is `InvalidInput` from the worker, without a revision |
| `CustomNavigation.Runtime.SpatialQueries.QueryFailed` | Each Detour allocation of a raycast's and a search's setup failing in turn gives `QueryFailed` with the mesh's revision; the next query on the same worker succeeds |
| `CustomNavigation.Runtime.SpatialQueries.Shutdown` | One worker holds a search while a raycast and a projection wait in the queue: a shutdown ends all three as `Cancelled` before the worker stops; later submissions of each kind are `ShutDown` |
| `CustomNavigation.Residency.LoadOrder` | Two adjacent tiles loaded in either order give the same mesh and the same route across their seam, without the game thread |
| `CustomNavigation.Residency.Reload` | Unloading the middle of three tiles makes the route across it `Partial` at the seam; loading it again restores the mesh and the route, with a newer generation |
| `CustomNavigation.Residency.Padding` | A floor beside a resident tile keeps it walkable up to the seam without being queryable (`Unloaded`); explicitly empty input erodes it, also when emptied later |
| `CustomNavigation.Residency.MissingInput` | Loading without neighbour input and removing input that resident tiles read are `MissingInput` with one error per reader; unloading the readers and removing the input in one request passes |
| `CustomNavigation.Residency.SeamInput` | Changing shared input rebakes both readers with the new input revision; unloading a tile rebakes nothing; input no resident tile reads keeps the mesh and revision, and a reloaded tile reads it |
| `CustomNavigation.Residency.Generation` | A bake paused for the first load of a tile: after an unload and a reload the first load never publishes; the reload does, with its own generation, equal to a fresh region |
| `CustomNavigation.Residency.FailedBuild` | Broken neighbour input fails the build and publishes nothing; the repair restores the mesh; a cancelled load publishes nothing and an empty request then builds every resident tile |
| `CustomNavigation.Residency.Coverage` | `Partial` across an unloaded tile, `GoalUnloaded` and `StartUnloaded` into and out of it, `GoalOffMesh` far above a loaded tile; projections, raycasts and reachability searches give `Unloaded` there and `NoSurface` above loaded tiles or outside the grid; a raycast stops at the last loaded seam |
| `CustomNavigation.Residency.Pending` | A region whose build is held is `MeshUnavailable` while another answers; a loaded, explicitly empty tile gives `GoalOffMesh` and `NoSurface`, not `Unloaded` |
| `CustomNavigation.Residency.Validation` | Coordinates outside the grid, input set twice, set and removed, a tile loaded and unloaded, a null chunk, no region id, an unknown region and an old `ExpectedRevision` are refused |
| `CustomNavigation.Residency.Mode` | Residency of a region that builds every tile, geometry in a caller-driven region submission and updates of one are refused; a new coordinate frame forgets the old tiles and input |
| `CustomNavigation.Residency.Stacked` | A deck over the floor of one tile: both surfaces project before an unload and after a reload, the deck is `Unloaded` in between |
| `CustomNavigation.Residency.TileLimit` | A load past `MaxResidentTiles`, also of another region, is `QueueFull`; a swap in one request fits, and removing a region frees its tiles |
| `CustomNavigation.Residency.StalledReader` | A held query keeps its replaced mesh alive: builds are `QueueFull` at `MaxRetainedMeshBytes` and unloads pass; the query ends `MeshUnavailable`, and loads pass again once it lets go |
| `CustomNavigation.Residency.Saturation` | With the build table full, a load is `QueueFull` and an unload is accepted beyond the limit; `Shutdown` gives every request a terminal result |
| `CustomNavigation.Residency.Streaming` | A 3 × 3 window streamed across a 6 × 3 grid: each step bakes only the entering column and the result equals the window loaded at once; logs bake, assembly and publication times and memory |
| `CustomNavigation.Residency.Interleaved` | A request accepted while another is being planned: input removed in between makes the other's load `MissingInput`; a load in between is superseded by the other's build, which publishes both loads |
| `CustomNavigation.API.*`, `CustomNavigation.Workflow.*` | Raw Recast and Detour smoke tests |

Coordinator tests swap in a manual executor (`SetBuildExecutorForTesting`, `SetAutoScheduleForTesting(false)`), so the test decides exactly when jobs run (`FManualQueue::RunWorkers`) and when results are applied (`ProcessCompletedBuilds`). They also set a fake clock (`SetClockForTesting`) and zero debounce, so scheduling is deterministic. Path tests do the same through `FCustomNavPathTestEnv`, and tile tests through `FCustomNavTileTestEnv`, which counts launched jobs to prove which tiles went through Recast.

Runtime tests use the real workers. `FCustomNavRuntimeTestGate` holds them at a chosen bake or query through `FCustomNavRuntimeConfig::ProbeForTesting`, so a test knows exactly what is running when it submits, cancels or shuts down. `FCustomNavRuntimeTestEnv` only sleeps and polls, without a world or a tick.

## Limitations and known issues

- **Tiled regions are bounded and local to one region.** A tiled region holds at most 256 tiles and 65536 cm, must be a whole number of tiles and keeps every tile in memory. `FCustomNavRuntime` can load and unload the tiles of a [caller-driven region](#tile-residency), but within the same grid, and there is no World Partition integration. Tiles bake one at a time on the shared build thread, and every publication reassembles the whole Detour navmesh on the game thread from cached data. Single-region builds are still limited by `MaxGridCells`.
- **Path queries search one region.** A route cannot cross from one region into another; inside a tiled region it crosses tile seams. The subsystem's queries run synchronously on the game thread (`FCustomNavRuntime` has its own query thread), all walkable areas cost the same for routes (only reachability searches of `FCustomNavRuntime` take area costs), and there are no off-mesh links.
- **Geometry only from providers.** The level is not scanned: only registered boxes and static mesh components (and custom providers) contribute; there is no automatic collection of landscape or other collision yet.
- **Static mesh collision.** Instanced and spline mesh components, tapered capsules and level sets are not supported. The core provider reads only complex collision, which has no inside: register obstacles that stand on a floor through an obstacle-only provider (`Area` = `Null`), whose walls and top block the agent, or enable CustomNavigationChaos for solid simple shapes; a floor enclosed by a closed complex mesh stays as an unreachable island. Static mesh LODs and per-section collision flags are honoured through `GetPhysicsTriMeshData`, but not covered by automation tests (that needs a built test mesh). The providers have been verified in the editor (automation tests, cooked path simulated); a packaged build has not been tested yet.
- **One build thread for the whole process.** Builds of all worlds (editor, PIE clients) run one after another on `CustomNavBuild`; there is no parallelism across cores yet.
- **The data-only runtime is not connected to a world.** It has no providers, no drawing and no editor preview, and the subsystem does not run on top of it. It has one build and one query thread per runtime, builds tiled regions only and never publishes a stale mesh. A caller-driven region rebuilds and reassembles as a whole: while one tile bakes, the entire region is `MeshUnavailable`, and each publication assembles every resident tile again.
- **One build per world at a time.** Under constant changes a region gets a stale mesh about every `MaxLatencySeconds`, not a current one.
- **Vendored Recast lives in `CustomNavRecast`.** The engine's `Navmesh` module has its own Recast and Detour with the same names, so the vendored copy is wrapped in a namespace to link into one binary in monolithic (Game) builds. Code that calls it directly writes `using namespace CustomNavRecast;` or qualifies the names.
- Actor rotation is ignored for the debug actor's volume. Only axis-aligned bounds are supported.
- **Box transforms.** A tilted box (no axis vertical, even slightly) is still a correct closed obstacle, but gets no solid volume, so a small walkable patch can remain on the floor inside it; an obstacle-only box gets a hull volume instead (see [Box provider](#box-provider)), so it never keeps a walkable top, but it also blocks walkable space under its raised side. A box under a parent with non-uniform scale and a rotated child is sheared in Unreal, which `FTransform` cannot express: the provider uses the component's `FTransform`, not the true sheared shape.
- **Small box tops vanish.** After erosion by `AgentRadius`, a top smaller than `MinRegionAreaCells` is dropped by Recast; this is normal Recast behaviour.
- **Box and mesh changes are polled.** The providers learn about changes only when their owner calls `GatherChanges`; the debug actor does it every `BoxPollInterval`.
- Cancellation granularity is one Recast stage (one row of cells while solid tops are marked).
