# Path query performance investigation

On the 256-tile scene, a small delay between public `CollectPaths` calls raised throughput for distinct routes from **6.53–6.63k to 8.18–8.24k paths/s**. The increase was **24–25%** in two paired runs. The largest remaining opportunity for distinct long routes is running more searches in parallel. Exact route reuse has more upside where callers actually repeat identical requests.

All experiments are in the test module and call existing runtime and Detour APIs. Baseline runtime and library revision `78e50526702152b42ef94861bf5a3bff18f4c1b4`, Unreal Engine 5.7 Development Editor on a Ryzen 9 9950X3D, Windows, headless. Both experiment tests passed in two fresh editor processes with the final three-mode harness. [Original baseline](RuntimeBenchmark.md)

## Collection cadence

The existing caller repeatedly scans its entire pending list, entering the shared state lock once per block of 256 handles. The worker takes that same lock to take a request and publish its result. Tight polling can finish many redundant scans before the worker publishes another route. The public-API experiment adds `SleepNoStats(0.001f)` after an unfinished collection. The tail diagnostic checks the last handle with a test-only API and holds results until the final collection, using the current single worker's FIFO behavior. [Collection and worker locks](../Source/CustomNavigationUnreal/Private/Runtime/CustomNavigationRuntimeStatePaths.cpp) · [Polling experiment](../Source/NavigationTests/Private/Tests/CustomNavigationRuntimePollingExperiment.cpp)

Each row covers 24 measured bursts of 1,024 requests per process after warmup. The same requests are submitted in each of the three modes and mode order is balanced. Repeated bursts hold the same route throughout each burst. Distinct bursts use 1,024 unique endpoint pairs, offset around the same two cross-region anchors. This keeps route distances similar but samples a small part of the full map's start/goal distribution. The same corpus is replayed across trials. Burst time includes submission and collection of all results. The p50 column is the range of the two run medians and p95 is the higher run p95. Inspections count pending handles passed to the collector plus the diagnostic's single-handle checks.

| Tiles | Corpus | Collection mode | Burst p50 (ms) | Burst p95 (ms) | Mean inspections per burst |
|---:|---|---|---:|---:|---:|
| 4 | Repeated | Eager | 4.06–4.41 | 5.55 | 669.0k–747.5k |
| 4 | Repeated | Paced (1 ms sleep requested) | 3.47–3.53 | 4.38 | 2.1k–2.2k |
| 4 | Repeated | Tail polling | 2.76–2.87 | 2.94 | 14.7k–15.2k |
| 4 | Distinct | Eager | 5.58–5.80 | 9.16 | 1.09M–1.14M |
| 4 | Distinct | Paced (1 ms sleep requested) | 3.96–4.03 | 5.68 | 2.3k–2.4k |
| 4 | Distinct | Tail polling | 3.63–3.68 | 4.32 | 19.9k–20.4k |
| 256 | Repeated | Eager | 94.54–98.36 | 104.05 | 25.25M–25.61M |
| 256 | Repeated | Paced (1 ms sleep requested) | 66.22–67.06 | 83.86 | 19.3k–19.6k |
| 256 | Repeated | Tail polling | 88.42–88.73 | 90.64 | 505.7k–507.9k |
| 256 | Distinct | Eager | 154.39–156.70 | 161.56 | 41.56M–41.68M |
| 256 | Distinct | Paced (1 ms sleep requested) | 124.23–125.24 | 128.50 | 34.2k–34.4k |
| 256 | Distinct | Tail polling | 140.58–141.62 | 144.68 | 840.3k–843.7k |

On 256 tiles, pacing took **124–125 ms** per distinct burst at the median versus **154–157 ms** with eager polling. The p95 fell from as high as **161.56 ms to 128.50 ms**. Pacing cut the mean number of handle inspections by about **1,200×**, from about **42 million to 34,000 per burst**. The repeated-route case reached **15.3–15.5k/s**, compared with **10.4–10.8k/s** in the paired eager runs. The original 9.7k/s used the same repeated-request pattern under a separate tight-polling run.

For callers that already collect periodically, measure their actual cadence before budgeting the gain. At low queue depth, a collection delay can dominate an otherwise fast path. For a runtime API improvement, test a coalesced completion signal or bounded ready-drain interface. Preserve per-handle terminal results, cancellation, and the extraction-time revision check. Test lost-wake races and keep notification bookkeeping bounded when callers also use the existing collector. Tail polling is useful as a diagnostic only.

## Where the search time goes

The phase probe called the existing Detour functions on the same tiled fixtures. Each process measured 4,096 varied cross-region endpoint pairs per grid, using the normal filter and default path limits. It alternated which projection variant ran first. For every endpoint it checked that precisely one tile overlapped and compared status, polygon reference, double-precision projection and float routing anchor. It measured native calls with reused scratch, excluding the runtime queue and result marshalling. Mean time ranges across the final two processes, in microseconds per path:

| Tiles | Current projection, two endpoints | Indexed tile lookup and projection | A* corridor | Funnel | Warm query init |
|---:|---:|---:|---:|---:|---:|
| 4 | 1.00–1.41 | 1.02–1.42 | 1.11–1.55 | 0.28–0.43 | 0.020–0.030 |
| 256 | 2.22–2.65 | 1.27–1.50 | 115.86–125.88 | 2.68–3.15 | 0.033–0.043 |

A* accounted for roughly **95–96%** of the measured native call time for these long distinct routes. The existing precise projection probes every tile slot twice, which is **524,288 slot checks per 1,024-path burst** at 256 slots. Calling the existing single-tile precise routine with an indexed lookup saved **0.95–1.15 µs per route** in the final 256-tile phase runs, about **1 ms per 1,024 routes** before any production eligibility-check overhead. The 4-tile measurements showed no consistent improvement. [Path wrapper](../Source/CustomNavigationUnreal/Private/Query/CustomNavigationPathQuery.cpp#L100) · [Native phase probe](../Source/NavigationTests/Private/Tests/CustomNavigationPathPhaseExperiment.cpp)

An exact wrapper fast path should select one candidate using the actual immutable tile header bounds. Fall back to the original precise scan when a projection box crosses a seam, overlaps multiple candidates or layers, or cannot be certified. Reimplementing multi-tile nearest-polygon ranking could change climb preference, precision or tie order. This experiment measured the single-candidate branch on a certified fixture.

## Bigger opportunities

1. **Parallel query workers for distinct requests.** Each worker can own its mutable query and scratch buffers while sharing the published immutable mesh. Start with two opt-in workers and retain the one-worker default. The current path table owns one running request and one reservation; the pool needs per-job cancellation, reservations that survive cancel-and-collect, compatible FIFO dispatch and shutdown, and a documented completion ordering policy. From the measured **8.2k/s** paced distinct baseline, a simple Amdahl model with **10–30% serial overhead** puts two workers at **12.6–14.9k/s** and four at **17.3–25.2k/s**. These figures are sensitivity estimates. Validate with 1/2/4 workers, distinct routes, steady edits and multiple request producers while measuring queue wait, service, collection latency, CPU and peak reservations. [Worker ownership](../Source/CustomNavigationUnreal/Private/Runtime/CustomNavigationRuntime.cpp#L27) · [In-flight accounting](../Source/CustomNavigationUnreal/Private/Runtime/CustomNavigationPathTable.h#L68)
2. **Exact-result reuse for repeated traffic.** A cold burst of 1,024 identical requests can reuse one search and avoid **1,023 searches**. A bounded worker-local cache is the simpler starting point. Key it by the resolved mesh instance/revision, ordered exact endpoints, projection extent and all work limits. Read it after selecting the current mesh, preserve per-handle results and waypoint budgets, and skip caching transient failures. The benchmark repeats the same corpus across trials, so a cache evaluation should also rotate to fresh endpoint pairs between bursts. At a hypothetical 75% removable cost per hit, a 25% hit rate models **1.23×** throughput and a 50% hit rate **1.60×**, before extra cache overhead. Use real request traces for hit rates. For a shared goal with different starts, exact goal projection reuse is possible, but each start still needs its own corridor. [Baseline burst generation](../Source/NavigationTests/Private/Tests/CustomNavigationRuntimeBenchmark.cpp#L207) · [Current mesh and result freshness](../Source/CustomNavigationUnreal/Private/Runtime/CustomNavigationRuntimeStatePaths.cpp)
3. **Scratch reuse and tighter locking.** The corridor and funnel each allocate transient scratch in the wrapper. Default buffers request about **4 KiB per path** combined. Bounded worker-local scratch would remove two allocation/free pairs per path and keep limits exact. Same-limit Detour query initialization already retains its pool and was below 0.1 µs mean in the measured fixture. Mixed limits that repeatedly grow and shrink deserve a separate benchmark. Batch admission, a single budget calculation per submission and fewer redundant wakeups are reasonable after profiling. The original large burst spent only about **0.3 ms** total in caller admission per 1,024 requests. [Temporary buffers](../Source/CustomNavigationUnreal/Private/Query/CustomNavigationPathQueryRoute.cpp#L15) · [Query initialization](../Source/CustomNavigationUnreal/Private/Query/CustomNavigationPathQuery.cpp#L49) · [Admission](../Source/CustomNavigationUnreal/Private/Runtime/CustomNavigationRuntimeStateSubmit.cpp#L152)

**Order of work.** Pace collection where the caller can tolerate delayed observation. For higher long-route capacity, prototype two query workers and compare on diverse traffic. Measure repetition in the game before adding a route cache. Treat indexed projection as a smaller follow-up when allocator and query-pool work are understood.

## Reproduce

Build the host project's Development Editor target, then launch it headlessly with:

```powershell
& $EditorExe $Project '-ExecCmds=Automation RunTests NavigationBenchmarks.PathPhases+NavigationBenchmarks.PollingExperiment' '-TestExit=Automation Test Queue Empty' -unattended -nullrhi -NoLiveCoding
```

Search the editor log for `NAVPHASE` and `NAVPOLL`. The two final local logs are under the host project at `Saved/NavigationBenchmarks/re7-path-investigation-paced/run-1/editor.log` and `run-2/editor.log`. These measurements cover a synthetic scene at stable revisions and one caller. Performance under rendering, real traffic, simultaneous rebuilds and a shared-lock worker pool still needs direct measurement.
