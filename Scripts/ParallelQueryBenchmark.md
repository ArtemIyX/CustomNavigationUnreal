# Parallel query burst benchmark

Two query workers delivered **13.2–13.7k paths/sec** on a burst of 1,024 distinct long routes. Four delivered **26.3–26.8k paths/sec**. Query work ran on dedicated background threads through the existing Detour API.

## Measurements

Two fresh Win64 Unreal Engine 5.7 Development Editor processes ran on a Ryzen 9 9950X3D with rendering and Live Coding disabled. Each case measured 24 bursts of 1,024 distinct endpoint pairs across a 16 × 16 tiled region after four warmup bursts. Counts were alternated between rounds. The caller collected through the public runtime API with a requested 1 ms sleep after incomplete polls. All submitted routes had to complete. Here, paths/sec is 1,024 divided by median end-to-end burst duration. Ranges span the two per-run estimates.

| Workload | Query workers | Burst p50 (ms) | Burst p95 (ms) | Paths/sec |
|---|---:|---:|---:|---:|
| Queries only | 1 | 127.2–138.7 | 152.7–165.2 | 7.38–8.05k |
| Queries only | 2 | 74.8–77.6 | 79.2–79.8 | 13.20–13.69k |
| Queries only | 4 | 38.2–39.0 | 41.5–42.0 | 26.25–26.82k |
| Concurrent rebuild | 1 | 140.1–153.5 | 159.0–160.1 | 6.67–7.31k |
| Concurrent rebuild | 2 | 77.7–78.9 | 80.1–81.4 | 12.98–13.18k |
| Concurrent rebuild | 4 | 39.4–39.6 | 40.5–41.2 | 25.83–26.00k |

Against one worker in the same run, two improved throughput **1.64–1.85×** and reduced p95 by **48–52%** without a concurrent rebuild. Four improved throughput **3.26–3.63×** and reduced p95 by **73–75%**. The mixed test started a full rebuild of a second 256-tile region before each burst. That region still had no published mesh at the end of every measured burst. In this case two query workers improved throughput **1.80–1.95×** and four improved it **3.56–3.87×**.

This benchmark uses synthetic geometry, one submitter/collector, long routes between opposite corners, and a quiet headless editor. The results describe draining bursts on an otherwise lightly loaded 16-core host. CPU contention, frame-paced collection, shorter routes, and multiple submitters can change the best worker count.

## Runtime behavior

The default is four query workers. Set `FCustomNavRuntimeConfig::NumQueryWorkers = 2` to use two workers, or set it to one for serial completion. Workers take requests from the same FIFO queue and use separate mutable Detour query state. A worker captures the published mesh at dequeue. Completions can overtake earlier requests when using multiple workers. Consume results by handle. [Runtime API](../Source/CustomNavigationUnreal/Public/Runtime/CustomNavigationRuntime.h) · [Configuration](../Source/CustomNavigationUnreal/Public/Data/Struct/CustomNavigationRuntimeConfig.h)

The runtime wakes query workers when the live queue first gains work. Each running path has its own cancellation flag and waypoint reservation; a collected cancellation keeps the associated reservation until its worker drains it. Result collection still checks revision freshness. External shutdown joins every worker. [Queue and reservation logic](../Source/CustomNavigationUnreal/Private/Runtime/CustomNavigationPathTable.cpp)

## Reproduce and inspect

Build the host project's Development Editor target, then run:

```powershell
& $EditorExe $Project '-ExecCmds=Automation RunTests NavigationBenchmarks.ParallelQueries' '-TestExit=Automation Test Queue Empty' -unattended -nullrhi -NoLiveCoding
```

Search the editor log for `NAVPOOL`. The two local comparison logs are in the host project's `Saved/NavigationBenchmarks/re7-query-workers/perf-1/editor.log` and `perf-2/editor.log`. [Worker sweep](../Source/NavigationTests/Private/Tests/CustomNavigationRuntimePollingExperiment.cpp)

Run a separate pass with `-trace=cpu,bookmark -tracefile=<absolute-path>.utrace` to collect the Insights timing scopes. In Timing Insights, inspect `CustomNav_SubmitPath`, `CustomNav_DequeuePath`, `CustomNav_SolvePath`, `CustomNav_FinishPath`, and `CustomNav_CollectPaths`. The worker threads appear as `CustomNavQuery1` through `CustomNavQuery4`. Compare the untraced runs for throughput. The recorded trace is under the host project at `Saved/NavigationBenchmarks/re7-query-workers/trace-1/query-workers.utrace`.

Verification also covered all 147 `CustomNavigation` automation tests. There were zero failures and six tests with warnings. The suite exercised concurrent submissions during rebuilds, a cancelled result collected while its worker still held a reservation, stale results across mesh replacement, and shutdown while all default query workers were active.
