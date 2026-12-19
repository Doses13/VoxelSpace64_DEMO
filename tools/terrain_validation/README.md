# Terrain validation

Chunk positioning is described in `../../VoxelSpace64/WORLD_COORDINATES.md`.
`../camera_controller_check.cpp` checks normalization, negative boundaries,
small movement at high frame rates, large chunk differences and teleports.
`../spawn_check.cpp` tests the actual sandbox save functions with large chunk
addresses and the previous spawn format. Build them like the Release diagnostics
below with the engine libraries. The procedural render check additionally
requires pixel-identical views after translating camera, terrain and meshes by
10^15 chunks, for both terrain modes and both source types.

## Procedural generation

The separate reusable base-map/ground-following checks are in
`../terrain_feedback_check.cpp`, using the actual production readback, cache,
generation and controller code. Build/run from an x64 VS developer terminal:

```powershell
cl /nologo /O2 /std:c++20 /EHsc /MD /I. tools\terrain_feedback_check.cpp /Fo"$env:TEMP\terrain_feedback_check.obj" /Fex64\Release\terrain_feedback_check.exe /link /LTCG x64\Release\VoxelSpace64.lib x64\Release\ezD3D12.lib d3d12.lib dxgi.lib dxguid.lib d3dcompiler.lib user32.lib
& .\x64\Release\terrain_feedback_check.exe
```

It validates raw 1024x1024 base exports with interpolation borders, exclusion of
microdetail/grass, neighbor seams, asynchronous readback and lifetime, bounded
nine-map residency, explicit requests, per-map/source staleness, discarded old
results, walking slopes/eye height/chunk crossings and preserved fly controls.
It requires the D3D12 debug layer. Production uses no waits for map feedback;
waits inside this diagnostic make validation deterministic.

Build Debug x64, then run from the repository root:

```powershell
cl /nologo /O2 /std:c++20 /EHsc /MDd /D_DEBUG /I. tools\terrain_validation\generation_check.cpp /Fo"$env:TEMP\generation_check.obj" /Fex64\Debug\generation_check.exe /link x64\Debug\VoxelSpace64.lib x64\Debug\ezD3D12.lib d3d12.lib dxgi.lib dxguid.lib d3dcompiler.lib user32.lib
& .\x64\Debug\generation_check.exe outputs/terrain_validation/generation_results
```

The optional output directory receives 514x514 `height.f32` and `color.rgba`
readbacks from a seeded 32km area (64m samples, including its neighbor border).
It also exports a 130x130 close-up and the GPU detail library as float4 height/RGB
texels, six layers of 5461 entries including all mips. It also exports 258x258
isolated grass fixtures and a 1026x1026 coastal probe (origin 2560,0m,
2m spacing including its neighbor border).
The check validates GPU height/color generation, immutable per-job settings,
seed repeatability and variation, runtime palette/height parameters, neighboring
chunk heights/colors, common samples between LODs, signed coordinates, odd/padded
row pitches, height/color stamps, table cache reuse and mip averages, increasing
land coverage and its endpoints, cliff/terrace/volcano controls, and invalid inputs.
The surface fixture checks sparse tall grass that remains green. The coastal check compares broad gentle beach area
with coves disabled, then searches for a shore-to-inland route with no step
above 0.35m rise/run. D3D12 error/corruption messages fail the run.
These readbacks exist only in the diagnostic. See
../../VoxelSpace64/TERRAIN_GENERATION.md for the API and integration boundary.

The incremental cache checks require bit-identical height/color/length/water textures
against fresh generation after signed and diagonal moves, thin strips, jumps,
generator revisions, size/LOD changes and ten queued movement frames. They also
check that stationary updates schedule no work, a narrow update generates less
than a full region, and shared working buffers are reused. GPU copy checks cover
subrectangles, padded source rows, destination offsets and invalid bounds.

The large-island fixture surveys 128km at 64m spacing with the sandbox's larger
geographic settings. It measures connected land and elevated water bodies,
requires a landmass over 10km, relief over 1000m and a lake over 1km, checks flat
lake water, common source LOD samples, neighboring chunks and moving lake-cache
strips. Optional exports include 2050x2050 `large_height.f32`, `large_water.f32`,
`large_color.rgba` and metadata. The seed-12345 survey measured a 19,456m land
span, a 3264m lake span and a 1944m maximum elevation. These spans describe the
generated outlines, not strict bounds on the nominal pre-warp radius parameters.

`procedural_benchmark.cpp` compares stationary, rotating and moving views in both
render modes at 1920x1080, recording per-frame CPU/GPU timings and regenerated
sample counts. See [saved timing results](../../outputs/terrain_validation/procedural_timings/RESULTS.md) for the
method, limitations, before/after values and reproduction command.

## Procedural rendering integration

```powershell
cl /nologo /O2 /std:c++20 /EHsc /MDd /D_DEBUG /I. tools\terrain_validation\procedural_render_check.cpp /Fo"$env:TEMP\procedural_render_check.obj" /Fex64\Debug\procedural_render_check.exe /link x64\Debug\VoxelSpace64.lib x64\Debug\ezD3D12.lib d3d12.lib dxgi.lib dxguid.lib d3dcompiler.lib user32.lib
& .\x64\Debug\procedural_render_check.exe outputs/terrain_validation/procedural_results
```

The optional second argument sets render distance for the compact fixture (default
1500 m). Captures default to 640x480 RGBA. The final two images, `flora-splats.rgba`
and `flora-columns.rgba`, use the sandbox's F3 palm strand bookmark at a 100 km
cap. This check compares planting on/off, repeats the chunk translation test
and verifies that wind moves foliage and reproduces the frame at the original time.
The generation check verifies the single-surface sandbox, the presence of
crowns taller than 10 m and unchanged terrain heights with foliage enabled.
It also compares a recentered canopy tile against a fresh generation and
checks the seeded river for both gently descending water and a steep fall.
At 2 m spacing the test traces downhill wet samples from two source lakes
to the ocean. It checks the through-lake and overflow branch and verifies
that the overflow pond has no downhill exit. It also compares wet sand
heights with and without detail stamps at the sunset beach.

For vegetation comparisons, run the Release benchmark twice from the same
directory as the shaders and foliage atlas. Use separate output folders.

```powershell
x64\Release\procedural_benchmark.exe outputs\lod\adaptive --foliage
x64\Release\procedural_benchmark.exe outputs\lod\reference --foliage-full
```

Both runs use identical 1920×1080 views of the jungle floor, cliff,
offshore forest, canopy and moving flyover. Each scene warms up for eight
frames and records 65 frames in `frames.csv`. The flyover moves 1.4 m per
frame. GPU times include the whole frame. Initialization and the one-time
view bake are outside the timed section. The render check also verifies
that switching F9 modes and back reproduces the original frame.

For the historical coastal comparison, run `procedural_benchmark.exe <output-directory> --coast`
beside the Release shaders and foliage atlas. This mode uses the sandbox generator,
100 km draw cap, 8-pixel columns and a 1920×1080 window. Each of five scenes
warms up for 24 frames and records 180 CPU submission and GPU timings in
`frames.csv`. The last scene moves 0.33 metres per frame. Wait for completion
between runs. The recorded before/after results and images are in
[the comparison viewer](../../outputs/cliffs/index.html).

The sandbox uses cooperative columns. F3 visits the palm strand.
F4 cycles through 27 views, beginning with Jungle trail, Plunge pool,
Flowering hills and Blue glade. Use F9 at Blue glade to compare baked
flowers with the original meshes. Forest from sea shows the cliff shrubs
from offshore. F3 and F4 switch to flight mode
and leave the saved spawn alone. Press F5 for walking. F6 toggles atmospheric lighting and waves in place.

The procedural render check verifies pink and blue flower coverage at Blue
glade in both F9 modes, checks the same colony beyond the flower draw
range and tests exact replay after streaming back. It also backs away from a
mountain at five distances to check that the centre of the cliff retains
foliage through the handoff from individual shrubs to distant columns.
It replays weather with wind held constant,
checks for motion below the horizon offshore, verifies the F6 round trip
and checks the plant depth cache. Wind, cloud travel and explicit renderer changes must reuse the
current shadow map. Moving the camera to the offshore bookmark must update
it once. Advancing solar time must refresh both light caches without
regenerating terrain. The test checks time wrapping and exact replay,
curved and flat terrain in both modes, 24-bit terrain color, dithered RGB 332
output, and a fullscreen round trip using the sandbox's own window
helper on a hidden window. The D3D12 debug layer must report no errors.

The sandbox enables `archipelagoRelief`, `tropicalBiomes` and `setFlora(true)`.
The generation check surveys the dominant habitat byte across two regions
and requires water and all ten land biomes. The mesh pass uses terrain-local
meters. Test at unit scale. Check root contact across LOD changes. Maximum
planting ranges are 420 m for palms, 75 m for hibiscus, 480 m for other trees,
105 m for understory and 63 m for grasses. The shader thins the outer band.
Runtime rules live in `TerrainBiomes.hlsli` and `FloraCS.hlsl`. See `floraModels.h`
for geometry and [the texture notes](../../sandbox/assets/flora/README.md) for the atlas.

Additional optional arguments are camera X Y Z pitch yaw, then output width
and height. For the saved full-resolution overview, use
`20000 1900 220 -250 0.12 0.95 1920 1080` after the output directory. The diagnostic checks
both render modes, generated-only scenes, generator priority over loaded maps,
restoring those maps, static/rotating cache reuse, moving fine-level replacement,
coarse-level retention, live seed/palette changes, signed/nonuniform transforms,
a separate LOD origin, terrain/mesh depth in both directions, and D3D12 errors.
It also renders the larger sandbox preset and an elevated lake in both modes,
checks static-frame stability and the local-water toggle, and exports
`large-{splats,columns}[-lake].rgba` at the requested output dimensions.
Close-downward views check actual draw constants for the four-centers-per-texel
limit and verify ground coverage for generated, loaded-base and loaded-detail
sources when the projected footprints grow beyond the screen-size target.

Saved `shoreline-grass` checks (seed 12345) found a 0.336m maximum grass spike
with all 3598 tested peaks green, and 21,837 gently sloping coastal samples
versus 219 with coves disabled.
The coastal flood fill reached 3730 samples above 25m from the shore. These are
deterministic diagnostic fixtures, not a guarantee of navigability for every
possible seed or settings combination. Debug and Release builds, generation,
both render modes, close-up density/coverage, and existing map depth/length/
tiling checks passed with zero D3D12 errors.

## Existing map rendering

`splat_length_check.cpp` runs the production GPU length preparation and splat
vertex shader against 100m straight and diagonal cliffs. It checks 0.5, 1, 2,
4 and 8 source-texel lattice steps for loaded/generated sampling, with splat
widths covering the horizontal lattice. All 20 central-wall coverage checks
must have zero uncovered pixels. It requires the D3D12 debug layer and exports
320x240 raw RGBA captures. Saved before/after fixtures are in
`splat_length_results`; the one-texel straight generated case went from 11,424
uncovered pixels to zero after the full-step correction. The coarser cases
also exercise the conditional neighbor-height fallback.

```powershell
cl /nologo /O2 /std:c++20 /EHsc /MD /I. tools\terrain_validation\splat_length_check.cpp /Fo"$env:TEMP\splat_length_check.obj" /Fex64\Release\splat_length_check.exe /link /LTCG x64\Release\VoxelSpace64.lib x64\Release\ezD3D12.lib d3d12.lib dxgi.lib dxguid.lib d3dcompiler.lib user32.lib
& .\x64\Release\splat_length_check.exe outputs/terrain_validation/splat_length_results/after
```

Run from the repository root in an x64 Visual Studio developer terminal, after building Release x64. These are standalone diagnostics; they do not change the sandbox or add runtime settings.

Build either source with the engine libraries:

```powershell
cl /nologo /O2 /std:c++20 /EHsc /MD /I. tools\terrain_validation\height_bounds_check.cpp /Fo"$env:TEMP\height_bounds_check.obj" /Fe"$env:TEMP\height_bounds_check.exe" /link x64\Release\VoxelSpace64.lib x64\Release\ezD3D12.lib d3d12.lib dxgi.lib dxguid.lib d3dcompiler.lib user32.lib
& "$env:TEMP\height_bounds_check.exe"

cl /nologo /O2 /std:c++20 /EHsc /MD /I. tools\terrain_validation\capture_check.cpp /Fo"$env:TEMP\capture_check.obj" /Fe"$env:TEMP\capture_check.exe" /link x64\Release\VoxelSpace64.lib x64\Release\ezD3D12.lib d3d12.lib dxgi.lib dxguid.lib d3dcompiler.lib user32.lib
Copy-Item x64\Release\TriangleVS.cso,x64\Release\TrianglePS.cso,x64\Release\TerrainSplatVS.cso,x64\Release\TerrainSplatPS.cso $env:TEMP
& "$env:TEMP\capture_check.exe" "$env:TEMP\terrain-captures"
```

`height_bounds_check` checks 24,000 deterministic rectangle queries against their covered texels, including odd dimensions, finite/wrapped bounds, signed coordinates, multiple periods, and rebuilds. It does not initialize graphics.

`capture_check` creates a hidden 640x480 window and captures 67 views using the sandbox's dfd2 assets plus synthetic flat and odd-sized terrain. It covers 8px through 64px splats, camera pitch/yaw/roll, a separate LOD origin, map boundaries, negative and nonuniform terrain scales, several LOD radii/overlaps, tiling, and render-distance caps. The debug layer is enabled when available; error/corruption messages fail the run. Each output is tightly packed RGBA8, 640x480 pixels.

For an exact comparison, pass an existing reference directory as the second argument:

```powershell
& "$env:TEMP\capture_check.exe" "$env:TEMP\terrain-after" "$env:TEMP\terrain-before"
```

The current 67 views were compared against an otherwise identical renderer with both block rejection and the map-plane wedge bypassed. To reproduce this reference without adding a runtime toggle, make a temporary copy of terrainRenderer.cpp. Replace `visit(visit,0,0,8);` with `for (UINT row=0;row<rows;++row) masks[row]=(1u<<columns)-1;`, and replace `if (!ClipToView(wedge,x0,z0,x1,z1)) continue;` with `if (x0>x1 || z0>z1) continue;`. Compile that diagnostic translation unit and link its object before VoxelSpace64.lib. The engine's source and library remain unchanged. Use identical shaders for both reference and optimized captures. This comparison checks visibility/order; it is not a reference for changes to the shader's surface appearance or depth convention.

`gpu_smoke` additionally requires the Debug x64 libraries and the D3D12 debug layer. It checks flat coverage, terrain/mesh depth, source lifetime cleanup, length/selection-border values, downward-only extension, resident-resource reuse, optional tearing setup and VSync toggling, 1mm reverse-Z depth separation at 1km, distance caps, and periodic base/detail sampling at signed seams.

```powershell
cl /nologo /O2 /std:c++20 /EHsc /MDd /D_DEBUG /I. tools\terrain_validation\gpu_smoke.cpp /Fo"$env:TEMP\gpu_smoke.obj" /Fex64\Debug\gpu_smoke.exe /link x64\Debug\VoxelSpace64.lib x64\Debug\ezD3D12.lib d3d12.lib dxgi.lib dxguid.lib d3dcompiler.lib user32.lib
& .\x64\Debug\gpu_smoke.exe
```

Readback and GPU waits occur only in these diagnostics. Performance measurements are recorded separately in ../df2_analysis/spans/measurements.csv and ../../VoxelSpace64/TERRAIN.md.

## Column renderer checks and comparison

Build Debug x64 first, then run the new coverage/depth/mode-switch checks:

```powershell
cl /nologo /O2 /std:c++20 /EHsc /MDd /D_DEBUG /I. tools\terrain_validation\column_check.cpp /Fo"$env:TEMP\column_check.obj" /Fex64\Debug\column_check.exe /link x64\Debug\VoxelSpace64.lib x64\Debug\ezD3D12.lib d3d12.lib dxgi.lib dxguid.lib d3dcompiler.lib user32.lib
& .\x64\Debug\column_check.exe
```

The check requires the D3D12 debug layer. It verifies mesh depth both ways,
straight-up/down and rolled views, negative/nonuniform transforms, negative
wrapped coordinates, distance limits, switching without a source reupload,
and dfg3 rendering. GPU errors and corruption fail the run.

Build Release x64 before benchmarking. Close the sandbox and other GPU-heavy
applications so they do not compete with the measurements:

```powershell
cl /nologo /O2 /std:c++20 /EHsc /MD /I. tools\terrain_validation\terrain_benchmark.cpp /Fo"$env:TEMP\terrain_benchmark.obj" /Fex64\Release\terrain_benchmark.exe /link /LTCG x64\Release\VoxelSpace64.lib x64\Release\ezD3D12.lib d3d12.lib dxgi.lib dxguid.lib d3dcompiler.lib user32.lib
& .\x64\Release\terrain_benchmark.exe dfg3 1280 720 outputs/terrain_validation/column_results/720p-final
& .\x64\Release\terrain_benchmark.exe dfg3 1920 1080 outputs/terrain_validation/column_results/1080p-final
```

The arguments are map name, output width, output height and output directory.
Run from the repository root. Shader CSOs are loaded beside the executable.
The harness compares 16px splats with 8px cooperative angular
columns, at identical camera poses and a tiled 20km cap. It measures seven
frames after two warm-ups per case. GPU timestamp queries measure recorded
commands after the clears and before Present. CPU timings include encoding
and Present but exclude the explicit GPU wait between samples. The moving
fixture advances 0.1m each frame; timings are short diagnostic samples, not
FPS percentiles or a sustained play session.

`timings.csv` contains the medians, candidate/sample/query counts, per-slot
pixel-storage capacity in MiB, exhausted segment count and camera position.
Exhausting a column segment's traversal budget fails the benchmark. Captures
are tightly packed RGBA8 at the requested dimensions, written outside timing.
The saved final runs also have PNG conversions. See
../../VoxelSpace64/TERRAIN_COLUMNS.md for results, implementation details and
the image-quality/memory tradeoffs; these algorithms are not pixel-identical.

The saved segment-height experiment is archived: the non-cooperative renderer
and the `segments` benchmark mode have been removed.

For a three-round comparison of 16px splats versus 8px cooperative columns, use:

```powershell
& .\x64\Release\terrain_benchmark.exe dfg3 1920 1080 outputs/terrain_validation/column_results/cooperative-1080p cooperative
python tools/terrain_validation/analyze_segments.py outputs/terrain_validation/column_results/cooperative-1080p
& .\x64\Debug\column_check.exe cooperative
```

This comparison uses independent sizes: 16px splats and 8px columns.
It uses three rounds with changing case order and identical camera poses. `column_check` now additionally checks sloped-surface
depth and static-frame stability. To exercise the shared-memory fallback even
on hardware that fits a 32-thread group in one wave, compile a diagnostic shader
with the Windows SDK's x64 `dxc` and pass its absolute path as argument two:

```powershell
dxc -T cs_6_0 -E CSMain -D VS64_COLUMN_FORCE_SHARED=1 -I VoxelSpace64 -Fo "$env:TEMP\TerrainColumnShared.cso" VoxelSpace64\TerrainColumnCooperativeCS.hlsl
& .\x64\Debug\column_check.exe cooperative "$env:TEMP\TerrainColumnShared.cso"
```

The first completed frame initializes the common roots, then the diagnostic
replaces the cooperative pipeline with this shader. Both versions run the
same coverage, depth, resource reuse and D3D12 error checks.

## Cooperative optimization variants

From the repository root after building Release x64 and recompiling the harness:

```powershell
& tools\terrain_validation\build_column_variants.ps1 -OutputDirectory "$env:TEMP\VS64ColumnVariants"
& .\x64\Release\terrain_benchmark.exe dfg3 1920 1080 outputs/terrain_validation/column_results/tuning-final-1080p tuning "$env:TEMP\VS64ColumnVariants"
python tools/terrain_validation/analyze_segments.py outputs/terrain_validation/column_results/tuning-final-1080p
```

The builder locates Windows SDK x64 dxc (or accepts `-DxcPath`) and compiles
matching CS/PS pairs with explicit experimental switches. `cooperative8` is
the frozen untuned algorithm; `optimized8` uses the production shaders. Other
cases isolate LOD math, angle math, column-major storage, step multipliers,
and cooperative large-span writes. Pipeline creation and shader replacement
are outside measured frames; the original pipelines are restored after each
case. All comparisons use width 8, three rounds and the same four poses.

The analyzer uses the untuned cooperative capture as reference when the
128-row original sweep is absent. `column_check cooperative CS_PATH PS_PATH`
can validate any matching experimental pair; omitting overrides tests the
production shaders. The forced-shared command above tests the current optimized
defaults too. C++/HLSL experimental switches are diagnostics, not a runtime
settings interface.
