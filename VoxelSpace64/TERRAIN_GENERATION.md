# Procedural terrain source

`TerrainGenerator` describes a seeded archipelago. It is independent of
`VoxelTerrain` and owns no scene object or graphics context. It also owns the
bounded CPU base-map feedback cache described in [TERRAIN_FEEDBACK.md](TERRAIN_FEEDBACK.md).
The public header is included by `VoxelSpace64.h`.

```cpp
auto generator = std::make_shared<VS64::TerrainGenerator>(12345);
generator->setLOD0SamplesPerSide(65536); // Default: logical samples per side.
generator->setReferenceSize(1024.0f);   // Default: meters per reference side.

auto depth = generator->getDepthGenerator();
depth.islandSpacing = 8192.0f;
depth.minIslandRadius = 80.0f;
depth.maxIslandRadius = 1400.0f;
depth.islandHeight = 600.0f;
depth.landCoverage = 0.22f; // Increase for more land; decrease for wider seas.
depth.seaLevel = 0.0f;
generator->setDepthGenerator(depth);

auto color = generator->getColorGenerator();
color.beachHeight = 5.0f;
color.rockSlope = 1.25f; // Rise/run.
generator->setColorGenerator(color);

terrain.setGenerator(generator); // Overrides loaded maps in either render mode.
// terrain.setGenerator(nullptr); // Restore loaded maps.
```

Settings setters validate a copy before replacing the previous settings. Zero is
a valid seed. Samples per side must be a power of two, up to 2^24. The reference
size defines sample density, not the world's extent or a repetition period.
At the defaults, LOD 0 spacing is 1024/65536 = 1/64m. LOD n spacing is
`LOD0Spacing * 2^n`. This is unrelated to the terrain's screen-space splat/column
sizes and to the radius at which rendering selects a LOD.

## Island shapes and art direction

The Pixel Islands references in `sandbox/assets/referance/Pixel Islands` guide
these defaults: large green land masses, broken rock shelves, sandy coves,
small outliers, and broad seas. The terrain is still a heightfield: no caves,
overhangs, tree meshes, clouds, or full ocean simulation are generated.

Defaults use 8192m regional chain spacing, 7200m curved chains of seven seeded
island centers, and base radii from 80m to 1400m. A major island anchors each
chain. Other islands use a biased size distribution, with independent height,
shape and feature choices. Centers bend along a regional direction instead of
forming a regular grid of equal cones. World-coordinate domain warping breaks
up shorelines and elongates neighboring islands into coherent groups.

`landCoverage` is a [0,1] density control: 0 produces seabed, 1 fills the remaining
sea with land. It is not a guaranteed percentage within each chunk. In the
32km, seed-12345 diagnostic sample, values .08, .22 and .55 produced about 5%,
13% and 27% land respectively. Radii and chain overlap also affect coverage.
Sizes are characteristic scales before coverage growth, elongation and warping.
Validation keeps all potentially contributing chains inside the 3x3 regional
lookup; unusually large radii/lengths require increasing regional spacing too.

Geometry combines regional height variation, coastline distortion, broad
landforms, mountain ridges, slope-feedback noise at five scales, narrow drainage
cuts, sharp coastal bluffs, stratified terraces, volcanic craters, occasional
fantasy stacks, and meter-scale surface noise. `erosionStrength` damps fine
noise on accumulated steep slopes and deepens valley cuts. This is an
**erosion-inspired approximation**, not a hydraulic/thermal water-and-sediment
simulation. It is deterministic in world coordinates and independent of chunk
borders. `pathStrength` creates winding dirt-track masks on low, gentle terrain;
it does not plan routes between settlements.

Useful depth controls are `landCoverage`, `chainLength`, `chainBend`,
`minIslandRadius`, `maxIslandRadius`, `heightVariation`, `islandElongation`,
`domainWarp`, `ridgeStrength`, `erosionStrength`, `erosionScale`, `cliffStrength`,
`terraceStrength`, `volcanoChance`, `craterDepth`, `pathStrength`, and
`fantasyStrength`. Amplitudes and feature probabilities are mostly [0,1];
distances/heights are meters. Geometry noise remains in HLSL, never on the CPU.

## GPU stages

Renderer owns `TerrainGenerationPipeline`. A game configures the source without
creating an ezD3D12 context. Generation records these dependent passes:

1. `TerrainGenerateDepthCS`: chains, multi-scale geometry and major features.
2. `TerrainGenerateHeightDetailCS`: reads the prior height map and stamps height
   details from the GPU detail table using altitude and world-coordinate masks.
3. `TerrainGenerateLengthCS`: prepares the neighboring-height slope bound used
   for downward splat stretching, including grass blades.
4. `TerrainGenerateColorCS`: altitude/slope materials, wet shelves, vegetation
   variation, rock strata and an optional baked relief cue.
5. `TerrainGenerateColorDetailCS`: reads that color map and height map, then
   stamps material-specific color details, additionally constrained by slope.

Both color passes classify the unstamped ground heights. Grass blade slopes
therefore do not become rock cliffs. Completed height/length buffers are reused
for the two color outputs; the extra material classification needs no new buffer.

The reusable detail library has its own `TerrainGenerateDetailTableCS` pass.
It generates six default 64x64 height/RGB tiles (spiky turf, taller grass clumps,
curved sand ripples, broad sand ripples, dirt clods, and rock facets), then six ordered box reductions down to
1x1. This work is cached per generator revision, not repeated for every region.
Visual pixels and mip reductions stay on the GPU. For that path the CPU uploads only
parameters and schedules work.

`getDetailLayers()` / `setDetailLayers()` expose up to 16 table entries. Each
`TerrainDetailLayer` selects a material, tile size in meters, patch size/coverage,
height/color strengths, two colors, a seed, altitude limits relative to sea
level, and slope limits. Height and color stamps use altitude/world masks and
the unstamped ground slope. Neighbor borders keep these stencils continuous
across adjacent regions at a common LOD.
A region's sample footprint selects the table mip. Height details fade when
their physical size becomes unresolved; distant colors keep the reduced mean.
An empty table disables these extra stamps without changing the base landforms.
Grass uses sparse positive height spikes (default layer strengths 0.38m and
0.55m), with filtered peaks fading at coarser LODs. Discrete props such as
shells are reserved for future mesh placement, rather than repeating detail tiles.

Each island bead has a seeded cove direction, an opposite sea-cliff sector,
and narrow beach/bluff sections between them. `TerrainDepthGenerator` exposes
`beachWidth` (default 110m, reduced for small islands), `beachSlope` (0.035 rise/run),
`coveStrength` and `coastVariation`. Coves recess the actual coast, suppress the
coastal ledges, and blend the gently rising beach into the inland heightfield.
Steep sea-cliff slopes take rock priority over the sand material.

Color settings include `beachHeight`, `shoreBlend`, `rockSlope`, `lushness`,
`vegetationScale`, `variation`, and palettes for deep/shallow seabed, sand, grass,
dirt, rock, cliffs and snow. The default snow line is 1400m so ordinary tropical
peaks remain green. `reliefShading` is an optional baked slope-lighting cue;
set it to 0 when supplying real dynamic lighting. Water color is based on the
raw generated depth, including the shelf around each coast.

Settings use a 368-byte constant layout in 512-byte aligned upload allocations.
Changing parameters updates constants and regenerates affected cached regions;
**it does not compile HLSL at runtime**. Changing the algorithm requires a new
shader build. There is no CPU terrain-noise evaluation. The separate base-map
feedback service performs bounded asynchronous readback for gameplay queries.

```cpp
auto details = generator->getDetailLayers();
details[0].heightStrength = 0.06f;
details[0].patchMeters = 24.0f;
generator->setDetailLayers(std::move(details));
terrain.setSeaSurface(true); // Optional sea/lake display, preserving raw depth.
```

## Large islands and inland lakes

The sandbox configures 65,536m regional spacing, 48km chains, a nominal maximum
island radius of 10km and a 3200m peak-height scale. Coverage, elongation, coastal
noise and domain warping alter the final outlines. Small islands remain in the
distribution. `heightSizePower = 0.75f` scales relief with island radius, keeping
small islands lower. Zero retains the earlier compact-island height profile.
The current sandbox preset and camera bookmarks live in [archipelago.h](../sandbox/archipelago.h).

### Relief, habitats and plants

The sandbox enables two optional generator settings. Both default to false.

- `TerrainDepthGenerator::archipelagoRelief` shapes the seabed, patch reefs,
  tidal flats, coves and exposed headlands. Inland it adds connected ridges,
  tributary gullies, volcanic rims and occasional resistant rock spires.
  The function in `ArchipelagoRelief.hlsli` also drives the walking cache.
  The walking cache follows the upper surface. With `coastalShelves` enabled,
  the column renderer also reads a separate clearance map below the cap.
- `TerrainColorGenerator::tropicalBiomes` uses elevation, local water, slope,
  rainfall and the same gully pattern to blend the ground cover. Offline surveys
  store the dominant biome ID in the alpha byte of an RGBA8 color map.
  Water is 0. IDs 1 through 10 correspond to beach, palm strand, lowland forest,
  mangrove inlet, lake margin, ravine, cliff, dry headland, cloud forest and
  volcanic summit. The live renderer uses the same 24-bit RGB data.

Use `terrain.setFlora(true)` for the mesh pass. `TerrainBiomes.hlsli` supplies
the same habitat weights to the terrain and plant shaders. Feed elapsed seconds
to `terrain.setWindTime(seconds)` each frame or hold it constant for comparison.
Rooted stems bend in a traveling gust. Leaf tips inherit the stem displacement
and add a separate flutter. Keep [plant textures](../sandbox/assets/flora/README.md)
photo-derived and point sampled.

Geographic scale does not change `referenceSize` or the finest sample spacing:
LOD 0 still has 65,536 logical samples per 1024m, or 1/64m spacing. Generated
heights already use **R32_FLOAT meters**, including the raw bed, rather than
8-bit image values. No switch to 16-bit is needed to preserve small grass details
on kilometer-high mountains. Loaded DF2 image formats are unchanged.

`TerrainDepthGenerator` exposes `lakeChance` (per candidate, up to three per
eligible island), `lakeMinIslandRadius` (3500m), `lakeMinRadius` (35m),
`lakeMaxRadius` (1200m), `lakeDepth` (20m), and `lakeElevationMin/Max`
(0.18/0.5 of that island's peak scale). Radii are nominal before domain warping
and the island-fit cap. A skewed distribution favors ponds and small lakes,
with occasional kilometer-wide basins. Centers are seeded in each island's
interior. Each candidate carves a rounded bowl and a blended dry rim, with its
own constant water elevation above sea level. This is analytic basin shaping,
not simulated drainage, a watershed solver or guaranteed connected waterways.

The depth pass writes a separate R32_FLOAT local-water texture alongside raw
heights. Outside basins it holds sea level. Height/color detail classification
uses the local water level, so lake shores get sand and submerged ground does
not get grass. Snow still uses global altitude. The water texture has the same
gutter and incremental overlap-copy/strip-generation rules as height/color/
length; terrain never reads it back to the CPU. It adds approximately 46MiB of
texels for fourteen 658x658 LOD regions with alternating cache textures.

## Water and atmospheric lighting

`VoxelTerrain::setSeaSurface(true)` makes either renderer display submerged
terrain at its generated water level (the sea or an elevated lake), using
colors derived from depth below that local surface.
The default display is a flat opaque surface with shared depth testing. Raw
underwater height textures and feedback stay intact. This setting is ignored
for loaded maps. The sandbox enables water and atmospheric lighting together.

Use `terrain.setAtmosphere(true)` and supply elapsed seconds through
`terrain.setWeatherTime(seconds)`. The first enabled procedural terrain
defines the scene's sun, weather and water displacement. Both settings default
off. F6 toggles the atmosphere and keeps the active palette. Foliage
animation has its own clock so either effect can be replayed in isolation.

- `Water.hlsli` displaces the visible surface in both terrain paths with three
  periodic waves. The maximum combined amplitude is 16.6 cm at sea and about
  5.6 cm in elevated lakes. Displacement tapers out in shallows and coarse LODs.
  During this pass, framebuffer alpha encodes the square root of water depth.
  The final composite restores opaque alpha. The water stays opaque even in
  shallows. Reflections trace the current screen's color and reverse depth in
  short pixel rows, fading to the sky near the screen edge. Offscreen objects
  do not appear in the reflected scene. The direct sun glint is a separate
  narrow highlight. It checks cloud transmission, the shadow map, reflected
  scene hits and a finer trace toward the sun across the resident terrain.
- `CloudDensityCS` builds a repeating volume of cumulus once. `CloudLightCS`
  relights the stored density and integrates the shadow on its bottom slice.
  Both the volume and shadow move by the same wind offset. Cloud shapes
  translate without changing over time.
- `terrainFlora.cpp` rasterizes the plant geometry with its alpha cutouts to
  a reusable 2048² depth map covering 144 m. It rebakes on a 16 m change of
  snapped origin, a new generator or revision, or a change to range or LOD
  radius, or when the light direction changes by a 0.05 degree step on the
  solar arc. The fixed wind pose keeps shadows still between updates. A
  soft edge hides the map boundary. Distant canopy shadows are omitted.
- `AtmospherePS` reconstructs position from scene depth after both terrain
  and mesh drawing. It samples the plant depth map and cloud occlusion,
  traces a few points on the streamed heightmaps for terrain shadows, and
  adds height-dependent aerial perspective. The horizon trace can miss narrow
  features. Set `reliefShading=0` for dynamic light. The sandbox reads
  normals from resident height textures instead of baking fixed highlights.

### Solar clock and display

`setTimeOfDay(hours)` wraps at 24 hours. The sandbox uses a stylized
equinoctial path at 14 degrees latitude with sunrise at 06:00, sunset at
18:00 and an opposing moon. The sun disc and sky gradients move continuously.
The two shadow maps share the same quantized angle. Changing time does not
invalidate terrain generation. The sandbox starts at 15:30 and runs one
day in 48 real minutes. Weather and wind keep running independently.

| Key | Sandbox action |
| --- | --- |
| F7 held | Advance one game hour per second, including while paused |
| F8 | Pause or resume the solar clock |
| F11 | Toggle borderless fullscreen on the current monitor |
| Home | Visit the sunset beach at 17:47 with lighting enabled |

The terrain cache stores 24-bit RGB and an 8-bit habitat ID per sample.
The final pass applies a 4×4 screen-space Bayer dither and RGB 332 quantization
after lighting, reflections, sky and plants. This also runs with F6 lighting
disabled. The swap chain remains RGBA8.

### Earth curvature

`setPlanetRadius(VoxelTerrain::EarthRadius)` enables the sandbox's
6,371,000 m radius. Zero selects the default flat projection. The sphere
is tangent to the camera's local plane. Both splats and columns apply
the spherical drop before projection and depth testing. The same transform
applies to water, flora, cloud altitude and terrain shadow rays. At a
horizontal distance of 100 km the drop is about 785 m.

World addresses, generated textures, walking queries and save positions
remain local Cartesian coordinates. Terrain does not wrap around a globe.
The radius assumes meter units and a terrain scale of one.

## Regions and boundaries

A `TerrainGenerationRegion` specifies an integer origin in the fixed LOD 0
sample lattice, an interior width/height (default 256), and a LOD. Origin
coordinates may be negative. The shader evaluates
`(origin + sampleIndex * 2^lod) * LOD0Spacing`, so samples shared between regions
at the same source LOD agree. Base landforms agree at common LOD coordinates;
small height stamps deliberately filter/fade with sample footprint. The algorithm does not reseed by chunk or repeat a finite map.

All output textures include a one-sample gutter: a 256x256 request produces
258x258 textures. Interior texel (1,1) corresponds to the requested origin.
The height gutter is generated from actual neighboring coordinates, rather than
duplicating the edge, so interior slope/color calculations agree across chunks.
Working dispatches evaluate an additional three-sample halo outside the output
rectangle. Only the valid central rectangle is copied into the textures. This
covers the composed height-detail and length stencils, so height, color and
length values at the output gutter also match neighboring requests. Retained
gutter values remain valid when a cache shift makes them interior samples.

Requests are limited to 4094 interior samples per side (4096 including borders).
A logical 65536x65536 map is never allocated. Integer origins and their borders
and working halos must fit signed 32-bit sample coordinates; floating-point precision limits very
large worlds before that. A large-world coordinate representation can be added
with streaming.

## Coastal overhangs

The sandbox enables `TerrainDepthGenerator::coastalShelves` with archipelago
relief, sea surface and cooperative columns. Exposed coastal sectors grow a
resistant cap. A second field describes the height of a wave-cut opening
above sea level. Continuous low-frequency erosion changes the reach of the
cut and narrower ridges leave rock supports. The field extends offshore
so filtering at the lip does not interpolate the opening shut.

The depth kernel writes clearance into the color scratch buffer before color
generation. In this mode each LOD's pair of R32 splat length textures stores
the clearance instead. Recentring copies and regenerates the same strips as
height, water and color. Switching back to splats regenerates lengths.
No additional resident texture is required per tile.

The column sweep tracks the ordinary ground horizon and a group-local mask
of rows already covered by rock. At each sample a shelf projects to an interval
above water. Clipping it against nearer ground and earlier intervals leaves
uncovered rays free to reach the ocean, the sky or a farther landmass.
Screen-space material codes 252 and 253 distinguish undersides and exposed
rock for the lighting pass. Shadow rays test the gap below the cap.

This first layer is specialized for tidal cliffs. Water fills the opening
over a nominal nine-metre bed. Walking, vegetation and terrain feedback use
the upper surface. Use flight to enter an arch. Openings taper at 16 m
sample spacing and close at coarser LODs. Views exceeding 32,768 angular
rows use only the upper surface.

## Rendering and residency

`VoxelTerrain::setGenerator(shared_ptr<TerrainGenerator>)` selects this source
for both Splats and CooperativeColumns. `getGenerator()` returns that selection;
`setGenerator(nullptr)` restores the loaded images. Loading/editing images does
not clear the generator or overwrite its outputs. A generated-only terrain needs
no CPU maps. Main loads the DF2 images, then selects a seeded generator and 8px columns.

Renderer keeps one square GPU region per spherical LOD, centered near the
terrain's LOD origin (camera by default). Spacing doubles at each source LOD,
matching the existing doubling radii. The default R0=4m and 1/64m spacing use
656x656 interior samples per level, plus gutters. Each region covers its full
sphere footprint with a guard area. Regions snap by 64 samples: rotation does
not regenerate terrain, and translation regenerates only levels that cross a
snap boundary. Generator setters advance a revision and refresh those levels.
The cache is bounded to active terrain objects/levels; evicted GPU allocations
remain pinned until their frame completes.

Recentered levels now copy their retained overlap to an alternate GPU texture
set, then generate only the newly exposed strips. Axis and diagonal shifts use
non-overlapping rectangles. Initial load, generator changes, incompatible grids
and jumps beyond the cached overlap regenerate a full region. Ordinary updates
reuse both texture sets and shared GPU working buffers. Constant uploads use
reusable 64KiB pages per frame slot, reset by the context's frame sequence only
after that slot's fence is complete. GPU resources remain pinned until their
commands finish; rendering and generation still use the same direct queue.

The alternate output set, including water levels, adds about 92MiB of texel storage at the sandbox's
14 levels and 658x658 output size, before driver padding. This trades resident
storage for allocation stability and a single retained-overlap copy. Coarse
regions still include their centers as well as their visible rings; ring-only
packing and background generation scheduling remain future improvements. Supported coverage
is currently 15 source LODs and 4094 interior samples per level; incompatible
radius/density/distance settings produce an explicit error instead of silently
clamping the texture footprint. Signed coordinate/float precision limits still
apply; this is not an unlimited-precision infinite world.

Generation uses meters directly. `setScale` and `setHeightScale` still control
loaded maps; procedural density/height come from the generator settings. The
scene object's transform applies to either source. `setTiling` repeats loaded
maps, while a generated source evaluates its non-repeating coordinate function.
`setMaxRenderDistance`, `setLOD0Radius`, `setLODOrigin`, and independent splat/
column sizes remain effective with either source.

Splat subdivision stops at two centers per active height texel axis (at most
four per texel area, within each LOD lattice). Both generated textures and
loaded base/detail maps use this limit. Steps remain powers of two; odd-sized
tiled base mips use their actual normalized texel spacing. LOD overlap still
draws the neighboring bands across their seam. When source-limited splats are
closer than their requested screen size can cover, the vertex shader enlarges
their footprint to cover the projected lattice cell instead of adding centers.
Visibility bounds include that footprint. Column sampling is unchanged.

Rendering does not inspect generated pixels. It uses conservative analytical height
limits for splat visibility tests. Generated columns currently use the same
safe global maximum for skip tests, rather than a tight local height hierarchy.
They can therefore do more traversal than the file-map renderer. Height/color/
length textures, generation dispatches and copies remain GPU-only. Base-map
feedback exports a separate 1m bare-ground grid; it does not read back the visual
textures or drive their visibility tests. See [TERRAIN_FEEDBACK.md](TERRAIN_FEEDBACK.md).

The optional flat sea surface is a first display aid. Mesh vegetation, animated
water and persistent world-edit stamps are not implemented.

LOD requests currently evaluate the same base height function at larger sample
spacing. Base landforms are point samples, not filtered/downsampled terrain;
the new material detail table does have filtered mip levels. Filtering
fine features and choosing conservative height reductions for the two renderers
remain a later LOD quality improvement.

`generation_check.cpp` validates repeatable GPU results, live seed/depth/color
changes, odd row pitches, negative-coordinate chunk edges, common LOD samples,
and D3D12 errors. It can export diagnostic height/color images; production does
not read those visual textures back. See `tools/terrain_validation/README.md` for the command.

`procedural_render_check.cpp` additionally renders both modes, tests source
priority and fallback, live revisions, static cache reuse, moving-level updates,
generated-only scenes, signed transforms, separate LOD origins, shared mesh depth, and checks
for D3D12 errors. Its captured fixtures show the generated archipelago.

## Validation and method references

The diagnostics verify repeatable seeds, world-coordinate seams, runtime depth/
color controls, cached detail tables, height/color stamp effects, true mip means,
coverage endpoints and increasing land area, cliff/terrace/volcano controls,
source fallback, cache recentering, and shared mesh/sea-surface depth in both
renderers, with D3D12 error checks. Saved captures and the GPU detail-table
preview are under `tools/terrain_validation/*results/island-chains*`.

Incremental checks additionally compare height/color/length/water bit for bit against
fresh generation after signed axis/diagonal shifts, one-texel strips, teleports,
seed changes, size/LOD changes, stationary updates, and queued frames. A GPU
copy test checks source/destination subrectangles and invalid bounds. The saved
1920x1080 rendered overview is pixel-identical to the preceding renderer.
See `tools/terrain_validation/procedural_timings/RESULTS.md` for the measured
movement-spike reduction and diagnostic methodology.

The multi-scale and derivative-feedback design uses the general ideas in
[Inigo Quilez's Behind Elevated notes](https://iquilezles.org/articles/function2009/function2009.pdf)
and [GPU Gems 3: Generating Complex Procedural Terrains Using the GPU](https://developer.nvidia.com/gpugems/gpugems3/part-i-geometry/chapter-1-generating-complex-procedural-terrains-using-gpu).
The island layout, material passes and heightfield implementation here are
specific to VS64; this is not an implementation of the volumetric mesher.
