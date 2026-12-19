# GPU column terrain option

`VoxelTerrain` supports two rendering paths:

```cpp
terrain.setSplatSize(16);
terrain.setColumnSize(8);
terrain.setRenderMode(VS64::TerrainRenderMode::CooperativeColumns); // Default.
// For development comparisons only, opt in with the following call.
// terrain.setRenderMode(VS64::TerrainRenderMode::Splats);
```

The sandbox always uses cooperative columns.
`setSplatSize(pixels)` controls splats; `setColumnSize(pixels)` independently
controls the column target screen width. Both default to 8 and reject zero.
`getSplatSize()` and `getColumnSize()` return the retained settings. Column vertical image resolution and radial sampling frequency remain
unchanged when width changes. Cooperative traversal retains its original fine
sampling step. Splat spacing
applies only to Splats. Both paths use the same resident
height/color/detail textures, tiling, transforms, spherical source LOD radii,
LOD origin and distance cap. Switching modes does not reupload those textures.
The column pipeline and its extra resources are created on first use.

## How the sweep works

`Renderer::RenderTerrainColumns` records a compute dispatch followed by a
fullscreen resolve before the mesh pass. All native GPU operations remain in
ezD3D12. There is no CPU terrain traversal, patch generation or readback during
camera movement.

The compute shader sweeps outward along each column's horizontal direction,
samples the heightfield, and fills only rows newly exposed above that column's
current horizon. Hills therefore hide subsequent samples without generating
overlapping quads. A maximum-height hierarchy skips intervals that cannot
expose another row. It is uploaded once per map revision into GPU storage.

Columns use **the configured column width in a terrain-aligned azimuth/elevation image**.
That angular image can contain more columns than the final screen. A conservative
angular sampling density determines the column count, divided by the configured
width. Width 1 retains the original one-pixel column path.
CooperativeColumns shares each full column across a 32-thread group,
as described below. The non-cooperative renderer and its shader have been removed.

Pitch and roll require this intermediate image: vertical terrain columns do
not stay vertical under an arbitrary camera rotation. The resolve maps each
actual camera ray into the angular image. Each filled pixel stores a height
segment equation and packed color (16 bytes total). Intersecting that segment
with the camera ray produces a world position and reverse-Z `SV_Depth`, so
meshes in front of and behind terrain use the normal shared depth buffer.

Height reads retain the existing bilinear selected-neighbor detail composition
and maximum-reduced height levels. Final color is nearest sampled. Source LOD
still doubles from `setLOD0Radius`, using distance from the common compensated
reference surface. Column spans fill continuously, so this path does not draw
overlapping spherical shells and does not use `setLODOverlap` or length maps.

This is a GPU heightfield sweep inspired by the column/horizon approach, not a
claim to reproduce DF2's exact implementation. Its segment interpolation and
camera-dependent sample positions also differ from world-anchored splats.

## Current limits and costs

This first column path targets cameras above a single-valued heightfield. It
does not render terrain undersides or caves. Colors are constant over a filled
span; grazing views and abrupt source LOD changes can show streaks or changes
in silhouette. It is an approximate sampled surface, not exact bilinear ray
intersection at every pixel.

Angular reprojection needs extra storage, particularly when looking almost
straight down and covering every azimuth. At 1920x1080 the measured overview
uses about 85 MiB of pixel storage per frame slot; the downward view grows that
to about 389 MiB per slot. Two frame slots are retained and buffers keep their
peak capacity. There is a 64-million-angular-pixel guard; extreme view sizes or
terrain scale ratios can exceed it and report an error. This is not yet a
memory-efficient solution for every high-resolution view.

Every segment has a 65,536-step traversal budget. Diagnostics record exhausted
segments; none exhausted in the saved fixtures. Exhaustion can truncate terrain
on more demanding configurations. The benchmark reads these counters after
timing; production never reads them back.

## Measured comparison

These original measurements use column width 1 explicitly. Wider columns now
use `setColumnSize` and require a separate comparison.

The measurements below include archived experiments with the removed
non-cooperative renderer. Segment-height comparisons are historical only;
the current benchmark compares 16px splats against 8px cooperative columns.

NVIDIA GeForce RTX 3080, Release x64, dfg3, tiled, R0=4m, 20km terrain cap and
camera far plane, VSync off. Each entry is the median of seven frames after two
warm-up frames. GPU timestamps cover recorded rendering/upload commands after
the clears and before Present; warmed runs exclude initial map preparation.
The harness waits between samples to isolate GPU cost. These are rendering
times, not full application FPS or frame-pacing statistics.

1920x1080 GPU milliseconds:

| View | 16px splats | 8px splats | 1px splats | 1px columns |
| --- | ---: | ---: | ---: | ---: |
| Overview | 0.292 | 0.983 | 70.747 | 2.337 |
| Near ground | 1.026 | 3.179 | 186.422 | 7.652 |
| Moving 0.1m/frame | 1.048 | 3.066 | 183.069 | 7.928 |
| Downward, with roll | 0.467 | 1.752 | 123.272 | 1.850 |

1280x720 GPU milliseconds:

| View | 16px splats | 8px splats | 1px splats | 1px columns |
| --- | ---: | ---: | ---: | ---: |
| Overview | 0.309 | 1.123 | 68.046 | 2.245 |
| Near ground | 0.849 | 2.997 | 182.597 | 7.267 |
| Moving 0.1m/frame | 0.873 | 2.847 | 182.049 | 6.781 |
| Downward, with roll | 0.463 | 1.759 | 126.156 | 1.120 |

The two algorithms produce different images, even at the same nominal pixel
size. Columns avoid the huge cost of shrinking the existing splats to one pixel,
but are not a general speed improvement over coarse splats. Near-ground traversal
is currently expensive: the 1080p fixture performs about 27 million height
samples and 254 million conservative bounds queries across its segments.
Reducing repeated traversal and improving those bounds is the next optimization
target.

The benchmark stores CPU timings, sample/query counts, traversal flags, camera
positions and storage sizes in
`outputs/terrain_validation/column_results/{720p-final,1080p-final}/timings.csv`.
Those folders also contain overview and near-ground PNG captures. The older
`720p` folder records an earlier, unsegmented implementation and is not the
final comparison above. Reproduction commands are in the validation README.

## Verification

Debug and Release builds succeed. `column_check.cpp` checks flat coverage,
mesh occlusion in both directions, vertical pitch, roll, signed/nonuniform
scales, tiled negative coordinates, distance caps, switching without reupload,
and real dfg3 detail maps, with zero D3D12 error/corruption messages.
The existing `gpu_smoke.cpp` splat regression checks also pass.

## Segment-height experiment at width 8

The saved `segments-1080p` run compares 128/64/32/16/8/1-row segments using
8-pixel columns, the same dfg3 fixtures and 20km cap above, on the RTX 3080.
Three rounds rotate/reverse the case order. Each round measures seven frames
after two warm-ups; the table reports the median of the three round medians.
Captures and counter readback happen outside timing. The sandbox was closed.

GPU milliseconds at 1920x1080:

| Segment rows | Overview | Near ground | Moving | Downward/roll |
| ---: | ---: | ---: | ---: | ---: |
| 128 | 2.385 | 6.869 | 6.896 | 0.735 |
| 64 | 2.381 | 6.499 | 6.994 | 0.743 |
| 32 | 1.827 | 6.873 | 6.885 | 0.830 |
| 16 | 1.225 | 7.981 | 7.942 | 1.286 |
| 8 | 1.181 | 9.701 | 11.627 | 2.313 |
| 1 | 5.174 | 87.066 | 85.662 | 18.782 |
| 8px splats, reference | 0.986 | 2.964 | 3.066 | 1.753 |

There is no overall winning smaller segment size. Eight rows roughly halve
overview cost but substantially worsen the near-ground and downward views.
Sixty-four rows give a small near-ground gain with no consistent moving-view
gain. The former production default was 128 rows; `Renderer::columnSegmentHeight` (now removed)
is an internal work partition accessed by the diagnostic harness, not a new
sandbox setting.

The near-ground height sample count rises from 3,344,553 at 128 rows to
392,610,109 at one row (about 117 times as many). Bounds queries rise from
31,802,434 to 3,780,918,026. Each independent segment repeats the near-to-far
search. These counters explain why simply subdividing further has poor returns;
they do not constitute a measurement of hardware occupancy.

Captures are not pixel-identical because each segment's horizon threshold
changes adaptive stepping. Compared with 128 rows, smaller segments have
less than 0.001% screen coverage disagreement in these fixtures. Overview
color changes affect up to 15.6% of pixels, but mean absolute RGB error remains
below 0.60 on the 0–255 scale. Captures were visually checked, and no traversal
budget was exhausted. This comparison is against the 128-row approximation,
not a ground-truth ray tracer or a test of motion stability.

The next experiment should share work within a column: a group samples a
batch of ordered distances together, computes the running maximum projected
height, fills visible spans, and carries the horizon to the next batch.
That can increase parallel work without having every vertical segment repeat
the entire traversal. It must preserve sample order, source-LOD transitions,
segment depth reconstruction and conservative skipping. Hidden samples within
each batch and synchronization add costs, so a speedup still needs measuring.
Cooperative traversal was not part of this segment experiment; its subsequent
implementation and comparison are below.

Full rounds, timing ranges, counters, PNGs and image comparisons are saved in
`outputs/terrain_validation/column_results/segments-1080p/`. Reproduce and analyze
with the commands in the validation README.

## Cooperative traversal

`CooperativeColumns` assigns 32 threads to one complete angular column. Each
batch samples 32 increasing distances in parallel. A prefix minimum of their
projected row indices gives the horizon seen by each sample. A lane writes only
the rows newly exposed by that sample; these spans are disjoint, so their
writes need no pixel atomics. The next batch inherits the resulting horizon
and previous sample for depth reconstruction.

The group also tests candidate skip distances concurrently. It selects the
largest conservatively hidden interval and advances the whole group together.
Sampling intervals account for the closest possible source LOD across the
batch, including a separate LOD origin and terrain transforms. They retain the
screen-space minimum step and the same selected-tile surface/color functions.

When the entire group fits in one hardware wave, the shader uses wave reads
and reductions. It records the group-to-wave-lane mapping instead of assuming
a particular lane ordering. Hardware with smaller waves takes a synchronized
shared-memory fallback. `VS64_COLUMN_FORCE_SHARED` is a diagnostic compiler
define that exercises that fallback on the RTX 3080 too. There are no new
ezD3D12 APIs or CPU texture uploads during camera movement.

The current implementation uses up to 65,536 batches per column, with a flag
for exhaustion. Endpoint-clamped duplicate samples are included in counters.
It still has the angular-image memory guard and above-heightfield limitations.
Its 32-sample batches and conservative source step differ from the old adaptive
sequence, so it is not a bit-identical scheduling change.

Same 1080p/width-8 dfg3 fixtures, RTX 3080, Release, VSync off, three rounds
with changing order and seven measured frames after two warm-ups per round.
GPU milliseconds are medians of the three round medians:

| View | Columns, 128 rows | Columns, 32 rows | Cooperative | 8px splats |
| --- | ---: | ---: | ---: | ---: |
| Overview | 2.604 | 1.813 | 0.223 | 0.983 |
| Near ground | 7.234 | 6.841 | 0.242 | 2.956 |
| Moving | 6.874 | 6.830 | 0.244 | 3.062 |
| Downward/roll | 0.730 | 0.825 | 0.481 | 1.752 |

Near-ground height reads decrease from 3,344,553 to 850,528, and bounds queries
from 31,802,434 to 215,466. Both the shared traversal and batched skip tests
change work count; the speedup cannot be attributed solely to more threads.
These are isolated warmed rendering costs, not full-game FPS or percentiles.
No measured case exhausted its traversal budget.

Captures were visually compared with the original sweep. Mean absolute RGB
error is below 0.69 on the 0–255 scale across these four fixtures, with up to
0.216% screen coverage disagreement. Fine colors and silhouettes can change
because the sample sequence changes; these measurements are not a comparison
against a ground-truth renderer. Production still starts in Splats mode so all
three modes remain directly selectable for visual comparison.

Debug checks pass for wave and forced shared-memory execution: flat and sloped
terrain/mesh depth, 1/8/16px widths, pitch/roll, negative/nonuniform transforms,
signed tiling, separate LOD origin, distance caps, mode switching and unchanged
static captures across reused frame slots. No D3D12 error/corruption messages
were reported. The original sweep passes the expanded checks too.

Saved rounds, image comparisons and captures are under
`outputs/terrain_validation/column_results/cooperative-1080p/`.

## Aggressive cooperative tuning experiment (sampling change reverted)

This experiment tested four changes. The increased radial step was later
reverted to restore the previous appearance; the nonvisual improvements remain.

- Store each column contiguously instead of scattering its rows through a
  row-major angular image. Both column renderers and resolve use the same
  address helper, so this layout change does not alter their output.
- Use float exponents/mantissas for power-of-two LOD classification and compare
  squared distances for the cooperative radius test. This removes per-height
  square roots and logarithms. Boundary rounding can differ, but these fixture
  captures were identical for this change alone.
- Increase the cooperative radial step with the configured column width, up to
  an 8x multiplier at width 8 or above. The source mip still follows the same
  spherical LOD policy. This reduces sampling frequency, not the angular image's
  vertical resolution; nearest colors and filled spans give a coarser stepped
  appearance. Width 1 retains the fine traversal step.
- For batches exposing at least 64 rows, share the visible segments in group
  memory and distribute the pixel writes across all 32 threads. Each row finds
  its first exposing segment in the prefix-minimum array. This removes long
  single-lane store loops. Smaller spans retain the cheaper direct writer.

The large-span writer is important: larger steps alone made the downward view
slower despite fewer samples. Distributing those writes resolves that cost.
The tested angle approximation had little benefit and is disabled in production.
Compile-time experimental switches remain available only for the diagnostic
variant builder; no new sandbox settings were added.

The archived aggressive run used the then-current Release shaders against explicitly
compiled untuned shaders in the same process. RTX 3080, 1920x1080, dfg3, width
8, tiled 20km cap, three rounds with changing case order; seven frames after
two warm-ups per case/round. Table entries are median round medians, in GPU ms:

| View | Before tuning | Aggressive experiment | Speedup |
| --- | ---: | ---: | ---: |
| Overview | 0.240 | 0.101 | 2.36x |
| Near ground | 0.261 | 0.108 | 2.43x |
| Moving | 0.263 | 0.108 | 2.45x |
| Downward/roll | 0.483 | 0.141 | 3.42x |

Near-ground height samples fall from 850,528 to 198,688; bounds queries fall
from 215,466 to 27,236. No traversal budget was exhausted. These timings cover
warm rendering commands before Present, not application FPS. Timing ranges,
CPU times, all intermediate variants and counters are saved in
`outputs/terrain_validation/column_results/tuning-final-1080p/`.

The larger step intentionally changes appearance. Across the four captures,
mean absolute RGB difference versus the untuned path is 1.59–5.26 on the
0–255 scale; sky/terrain coverage disagreement is at most 1.062%. It can miss
narrow height features and produce more pronounced stepping. Both storage
layout and parallel row writing preserve the corresponding sampled image;
the reduced sampling is the quality/performance tradeoff.

Production wave and forced shared-memory variants pass the expanded Debug
checks: mesh depth against inclined terrain at widths 1, 8 and 16, flat coverage,
camera transforms, signed tiling, distance caps, separate origin, resource reuse
and identical static captures across reused frame slots. The original column
path passes as well. Debug and Release builds pass with no D3D12 errors in the
GPU checks.

Use `build_column_variants.ps1` and benchmark mode `tuning` to reproduce the
individual and combined experiments; commands are in the validation README.

## Original appearance restored

The larger radial steps were reverted. Production now uses a 1x multiplier
at every column width, restoring the original fine sampling sequence. Column
width only changes horizontal density. Column-major storage, cheaper LOD math
and cooperative large-span writes remain enabled.

The four 1920x1080 width-8 fixtures were rerun against the original cooperative
shaders. Every captured RGBA pixel matches: overview, near ground, moving, and
downward/roll. Height sample and bounds query counts match too. This verifies
these views; it is not a claim of exhaustive equivalence at every LOD boundary.
Depth and coverage checks pass, and Debug/Release builds succeed.

GPU milliseconds, median of three round medians using the same protocol:

| View | Original cooperative | Restored appearance, optimized storage/math |
| --- | ---: | ---: |
| Overview | 0.248 | 0.222 |
| Near ground | 0.270 | 0.250 |
| Moving | 0.272 | 0.253 |
| Downward/roll | 0.532 | 0.305 |

Saved comparisons and captures are under
`outputs/terrain_validation/column_results/appearance-restored-1080p/`. Benchmark
mode `appearance` compares only the frozen baseline and production shaders,
using the same shader-variant directory as `tuning`.
