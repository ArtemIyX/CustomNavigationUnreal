# Headless navigation runtime benchmark

Measured against `78e50526702152b42ef94861bf5a3bff18f4c1b4` on an AMD Ryzen 9 9950X3D (16 cores, 32 logical processors), Windows, Unreal Engine 5.7 Development Editor. Three independent headless editor runs passed. No performance threshold was applied.

## End-to-end results

Each cell shows the median of the three run medians and the highest of the three run p95 values, in milliseconds. A single-path sample runs with an empty query queue. Burst latency includes time waiting behind earlier requests on the same query worker.

| Operation | 4 tiles | 64 tiles | 256 tiles |
|---|---:|---:|---:|
| Full rebuild | 3.349 / 3.909 | 57.62 / 59.34 | 230.81 / 242.79 |
| One-tile edit | 0.845 / 1.021 | 1.021 / 1.166 | 1.576 / 1.691 |
| Single cross-region path | 0.0094 / 0.0125 | 0.0336 / 0.0513 | 0.136 / 0.185 |
| Drain 1,024 paths | 4.133 / 4.646 | 29.61 / 34.94 | 105.88 / 126.65 |
| Per-path latency during a burst | 1.803 / 3.735 | 15.54 / 30.11 | 54.49 / 108.61 |
| Approximate throughput at median burst duration (paths/s) | 247.8k | 34.6k | 9.7k |

A full rebuild of the 256-tile scene took 229–232 ms at the per-run median, with a 251 ms observed maximum. In the same scene one-tile edits had a 1.58 ms median and a 1.69 ms worst-run p95. The local edit still reassembles the region, which explains part of the gap between the small and large grids. A region can be unavailable to current-only queries while its new revision is building.

Single-path latency remained below 0.19 ms at the worst-run p95 across these scenes. The query worker took about 106 ms at the median to drain a 1,024-path burst on the largest scene. The low single-path latency and the longer burst reflect different queue depths.

## Caller and worker timings

Median of run medians / highest run p95, in milliseconds. These timings are reported separately because caller work and worker work can overlap.

| Operation | 4 tiles | 64 tiles | 256 tiles |
|---|---:|---:|---:|
| Full rebuild caller submission | 0.0044 / 0.0137 | 0.0178 / 0.0241 | 0.0487 / 0.0673 |
| Full rebuild worker snapshots | 0.0227 / 0.0464 | 0.550 / 0.623 | 2.492 / 3.472 |
| Full rebuild worker baking | 3.298 / 3.808 | 56.62 / 58.21 | 225.09 / 236.07 |
| Full rebuild worker assembly | 0.0086 / 0.0162 | 0.139 / 0.156 | 0.531 / 0.601 |
| One-tile edit caller submission | 0.0042 / 0.0119 | 0.0094 / 0.0210 | 0.0192 / 0.0313 |
| One-tile edit worker snapshot | 0.0066 / 0.0128 | 0.0074 / 0.0112 | 0.0074 / 0.0119 |
| One-tile edit worker baking | 0.815 / 0.975 | 0.821 / 0.939 | 0.834 / 0.902 |
| One-tile edit worker assembly | 0.0074 / 0.0132 | 0.0902 / 0.117 | 0.343 / 0.406 |
| Single path caller submission | 0.0015 / 0.0019 | 0.0015 / 0.0028 | 0.0015 / 0.0033 |
| Burst caller submission, 1,024 calls combined | 0.320 / 0.406 | 0.305 / 0.355 | 0.300 / 0.344 |
| Burst caller collection, nonempty calls combined | 2.511 / 3.078 | 3.181 / 3.617 | 3.450 / 3.843 |

The largest scene used 1,024 geometry chunks, published 4,049 walkable polygons, and held 1,313,384 bytes of serialized Detour tile data. That byte count excludes other runtime memory. Burst caller collection is the sum of nonempty calls spread over the burst, with empty polls excluded.

## Reproduce

Build the host project's Development Editor target with the plugin enabled, then run from the plugin directory:

```powershell
.\Scripts\Run-RuntimeBenchmark.ps1 -EditorExe 'C:\UE\Engine\Binaries\Win64\UnrealEditor-Cmd.exe' -Project 'C:\Projects\Example\Example.uproject'
```

The runner starts three fresh editors by default and verifies the automation verdict before exporting CSV. Use `-Runs` to change the number of runs or `-OutputDirectory` to choose another output location. Each run preserves its editor log and Unreal automation report. The test can also be run directly with `Automation RunTests NavigationBenchmarks.Runtime`.

This baseline explicitly uses one query worker. The fixture uses 12 m tiles, 20 cm cells, one floor chunk and three obstacle chunks per tile. The regions are 24 m, 96 m and 192 m square. Each process runs four warmups per operation and scene, then records 40 full builds, 40 edits alternating obstacle addition and removal, 500 individual paths, and 24 bursts of 1,024 paths. All measured paths must complete, and each measured edit must rebake exactly one tile. Endpoints cross the region and alternate directions between samples and bursts.

The driver submits through the public runtime API and polls until results are visible. Timings include worker scheduling and result delivery. They cover synthetic geometry on this CPU with rendering disabled, isolated operations, and prompt polling. Game-side geometry generation, rendering contention, simultaneous build/query load, and frame-paced collection are outside these measurements.
