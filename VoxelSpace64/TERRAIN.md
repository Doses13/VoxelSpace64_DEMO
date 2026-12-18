# Terrain and DF2 detail rendering

Sandbox owns a VoxelTerrain and loads its images. Scene traversal submits it to Renderer::DrawTerrain. Terrain rendering runs before meshes, shares their ordinary depth buffer, and uses ezD3D12 for every GPU operation.

The sandbox uses the default cooperative column sweep with 8-pixel columns.
Splats are disabled in the sandbox. The engine creates their pipeline only
when a caller explicitly selects `TerrainRenderMode::Splats`.
Their algorithms, limits, and measured comparison are in [TERRAIN_COLUMNS.md](TERRAIN_COLUMNS.md).
The splat-specific sections below describe the original path.

## Procedural source

Assign `terrain.setGenerator(std::make_shared<TerrainGenerator>(12345))` to use
GPU-generated height/color/length/water textures. This takes priority over loaded maps
in both render modes. `setGenerator(nullptr)` restores the maps. Main keeps its
map loading and assigns a generator afterward. See
[TERRAIN_GENERATION.md](TERRAIN_GENERATION.md) for settings, residency and limits.
The reusable CPU base-map cache and F5 walk/fly mode are documented in
[TERRAIN_FEEDBACK.md](TERRAIN_FEEDBACK.md).
The image/detail preparation below describes the file source.

## Sandbox API

Load an exported map folder with one call. The directory is the parent of the
map folders; both arguments are UTF-8. Dimensions come from height.png.

```cpp
if (!terrain.loadMap("dfg3", "C:/Users/shygu/source/repos/VoxelSpace64/sandbox/assets/maps/df2"))
{
    // Handle a missing or invalid map.
}
```

loadMap loads height.png and color.png plus the detail selection/height/color
bundle when present. detail_alpha_atlas.png is optional; without it the detail
color alpha is used. Partial detail bundles fail. Successful loads replace the
previous images together, including clearing old detail data for a base-only map.
A failed load preserves the existing images. Transform, tiling, scale, splat size,
and LOD/distance settings stay unchanged. The sandbox now selects dfg3.
The individual image-loading functions below remain available.

```cpp
terrain.setSize(1024, 1024);
terrain.setHeightmapFromPNG(path + "height.png");
terrain.setColormapFromPNG(path + "color.png");
terrain.setDetailSelectionFromPNG(path + "detail_selection.png");
terrain.setDetailHeightmapFromPNG(path + "detail_height_atlas.png");
terrain.setDetailColormapFromPNG(path + "detail_color_atlas.png");
terrain.setDetailAlphamapFromPNG(path + "detail_alpha_atlas.png"); // Optional.
terrain.setLOD0Radius(4.0f); // Default: 4m, then 8m, 16m, 32m...
terrain.setLODOverlap(1.0f); // Default: outer LODs start 1m inside the previous radius.
terrain.setTiling(true); // Default false; repeat all maps in X/Z.
terrain.setMaxRenderDistance(2000.0f); // World-space radius; zero removes this extra cap.
```

Check the boolean result of every load, as main does. Selection dimensions must match the base map. Height, color and optional alpha atlases must have matching dimensions, comprise whole 64x64 tiles, and contain at most 256 tiles. Square atlases and vertical strips are accepted. Selection values are raw byte IDs and must reference existing tiles; palette indices are not converted into palette colors. Height/alpha accept numerical 8-bit grayscale or indexed PNGs, not RGB or 16-bit height images. A failed detail load retains the previous data. Partial detail setup renders the base surface until selection, height, and color are all available.

The alpha PNG overrides the detail color PNG's alpha. Without an override, RGBA alpha is used. Alpha weights detail color against base color; it does not make the ground transparent. Source color is premultiplied once during preparation and reduced with its alpha to avoid dark/bright fringes. Source vectors stay unchanged.

The LOD origin defaults to the rendering camera. For a separate player use setLODOrigin(playerWorldPosition); useCameraLODOrigin() restores the default. Radii are finite positive world-space meters; getLOD0Radius() returns the configured value. setScale still specifies meters per base-map cell, setHeightScale defaults to approximately 0.5 meters per source byte, setSplatSize defaults to 8 screen pixels, and setSplatSpacingRatio defaults to 0.8.

setMaxRenderDistance accepts finite nonnegative meters and getMaxRenderDistance returns the value. It caps the reference-height centers by world-space distance from the same LOD origin; zero (the default) leaves camera clipping as the only distance limit. The camera's farPlane remains an independent limit for the entire scene. The final terrain band is clipped to the configured radius rather than rounded up to its next power-of-two boundary. Changing the cap does not upload textures.

setTiling/getTiling control repetition of the whole map. The default is finite terrain; the sandbox explicitly enables tiling with a 20000m cap. The repeat period is width * scale and height * scale in local terrain units, transformed with the object. Tiling is not multiple copied scene objects: a single world-anchored lattice extends beyond the original map bounds and samples the same resident textures. Negative coordinates wrap too. Base heights/colors, selection IDs, virtual detail neighbors, and length fields all repeat. Bilinear filtering crosses the actual opposite map edge. Coarse levels use normalized map periods so odd-sized maps retain the same world repeat period at every mip. Toggling tiling rebuilds the prepared resources once to update wrapped gradients and selection-edge bounds.

## Source images and reduced levels

The small reusable tile library is uploaded once per asset revision. It has seven independently generated resolutions: 64, 32, 16, 8, 4, 2, and 1 sample per tile side. Each level is packed into its own ordinary Texture2D atlas, with a duplicated one-texel border around every tile, including 1x1 tiles. Bilinear sampling cannot reach an unrelated tile. Vertical strips are repacked into at most 16 columns so padded atlases remain within texture dimension limits.

Color/alpha levels use 2x2 reductions of premultiplied colors. Height levels use the 2x2 maximum operation confirmed in saved DF2 assembly at 0046DB50-0046DB90. Raw detail bytes are scaled by heightScale / 128 (1/256 meter at the default height scale).

The base pyramid includes the selected tile's maximum height, following DF2's initial compensation in 0046E0F0. Fine detail uses a separate unadjusted base texture plus raw detail heights, corresponding to undoing that compensation at the four base corners in 00471C00. Subtracting a tile maximum from detail without compensating the base first was incorrect and produced a different height datum for each tile.

For bilinear detail height sampling, each of the four virtual texels resolves its own selection cell and tile ID. Filtering across a cell edge therefore uses the actual selected neighboring tile, never an unrelated neighbor in the atlas. There is no forced flattening/fade along tile borders. Base color interpolates during detail composition, as in DF2, while detail color and final splat colors remain nearest sampled.

Conventional alpha arithmetic, cross-cell height filtering, exact interpolation rounding, and near-patch phase are engine approximations. Original channel transfer tables are not reproduced. All exported source orientations are retained consistently; no independent detail-tile flip is introduced.

Base heights retain the recovered wrapped 3x3 preprocessing:

```
2 3 2
3 9 3
2 3 2

W = weighted source-byte sum
storedHeight = (W * 2259) >> 8
meters = storedHeight * (heightScale / 256)
```

The default constant-white result before detail compensation is 127.451171875m. Further base levels retain the maximum in wrapped 3x3 neighborhoods. Their colors weight the highest three samples by 4,3,3 and the remaining six by 1. The original channel lookup tables are approximated by direct byte-channel averaging. Coarse colors include the reduced detail color contribution before building this pyramid.

## Spherical LOD bands

LOD 0 uses full detail from the origin to lod0Radius. Level n has outer radius lod0Radius * 2^n. Level 1 is [max(0,R-overlap),2R), level 2 is [max(0,2R-overlap),4R), and so on. The default overlap is one world meter, subtracted only from the outer LOD's inner radius; its outer radius stays unchanged. setLODOverlap accepts finite nonnegative meters and getLODOverlap returns the value. The vertex shader rejects centers inside the inner hole or outside the outer sphere using this expanded interval. At level 6, tiles have reached 1x1 and base-map resolution. Coarser bands use the base pyramid. Bands draw coarse to fine with hard transitions and ordinary depth testing in the overlap.

Ownership uses full 3D world-space distance, including height and terrain transforms. It uses the common compensated base height as a stable reference; differently reduced detail heights would otherwise assign the same location to conflicting bands. Thus the radius surface follows the coarse reference terrain, not centimeter-scale detail displacement. Camera rotation does not change spherical ownership.

The world-anchored splat lattice doubles spacing across bands. Its initial power-of-two spacing accounts for screen size, FOV, terrain scale, splat width and spacing ratio. Inside LOD 0, additional density bands can interpolate the full-resolution detail image more closely to preserve nearby coverage; source detail remains at level 0. These negative density bands are not additional detail mip levels. Their overlap is capped at one lattice step in world space so tiny near-camera rings do not become nested one-meter disks. Distances are independent of camera-forward clip.w; clip.w is used only for normal camera clipping/projection.

setSplatSize already participates in that spacing calculation. Doubling width adds one to the lattice exponent, doubles center spacing, and reduces candidate density approximately fourfold. Intermediate widths can retain the same spacing until the next power-of-two threshold, increasing overlap temporarily. It is not a continuously adjusted screen-space grid, and changing splat width does not move the source-detail LOD radii.

## CPU-precomputed splat lengths

All base levels, all seven detail resolutions, the selection map, and the unadjusted base height texture remain GPU resident. Height/color reduction and length-map generation run on the CPU once per asset revision. Camera movement never rebuilds or uploads those textures. There is no terrain compute pass, expanded patch cache, candidate buffer, compaction buffer, or indirect terrain draw.

Each length texel stores a camera-independent bound on vertical height change per map-coordinate unit, rather than a length in screen pixels. For each source point, preparation takes the maximum absolute height difference to either X neighbor plus the maximum difference to either Z neighbor, divided by that level's sample spacing. A 3x3 maximum of these gradients covers interpolation around source texels. Base-map neighbors clamp in finite mode and wrap in tiled mode. Constant-height regions produce zero extra reach.

The same preparation runs separately for every base level and every isolated detail tile. Fine detail uses the unadjusted base length field, avoiding artificial slopes from tile-maximum compensation; coarse bands use the compensated base level's field. Detail lengths are stored in raw-byte units per base-map coordinate and multiplied by heightScale/128 in the shader. Padded atlas borders prevent unrelated tiles from mixing.

At each detail resolution above 1x1, a small base-resolution edge-length texture bounds transitions between the actually selected neighboring tiles. Preparation compares opposing borders for each used ordered tile pair, caches the pair result, and stores twice the resolution times the maximum border difference for each cell's four boundaries. The vertex shader includes that bound only near a cell boundary that its footprint can cross. This handles tile seams without expanding a full-world detail image or flattening the height field along borders. Matching borders produce a zero seam contribution even when tile interiors have different maxima.

In tiled mode those neighbor comparisons also include opposite edges of the selection map. Individual atlas tiles retain their isolated gradient fields; only actual virtual neighbors cross tile borders. Wrapping a bilinear detail neighbor requires at most one edge correction after the center is reduced to a map period, avoiding integer modulo/division in the height sampling path.

TerrainSplatVS samples the base length and, where applicable, the detail/edge lengths. It scales their combined slope by the full lattice step to get a local downward reach. Only the higher sample stretches toward its lower neighbor; using half a step left gaps on steep faces. The selected-tile edge check also uses the full step. It projects a single endpoint below the splat center to turn the reach into a pixel extension. The top remains the original square's top edge, with source-limited footprint enlargement still in effect. Only the bottom receives the extra slope extension. The projected extension is guarded near the camera and clamped below the visible viewport.

When lattice spacing exceeds two source texels, the local precomputed field can miss a narrow cliff between centers. A uniform shader branch then checks the eight actual adjacent lattice heights and makes the downward reach at least the greatest drop to those neighbors. This fallback uses the same world-anchored spacing, current height source, tiling and sea clamp. Normal and sub-texel lattices keep the precomputed-length path. It adds no centers to the drawing lattice and preserves the four-centers-per-source-texel density cap.

## Direct vertex rendering

The CPU submits batched strips of surviving blocks within each density/LOD band, updates camera/LOD constants, and binds the resident source/length textures. A generic triangle-strip topology in ezD3D12 lets each instance use four vertex invocations to produce its two triangles. The vertex shader determines the center from the world-anchored lattice, tests spherical ownership, samples height/color, and emits the rectangle. All corners keep the center depth, preserving ordinary terrain/mesh depth testing and the existing flat-splat approximation.

Only a per-frame constant buffer is needed. Its capacity includes up to eight strips for every possible band, so walking into the terrain does not grow the allocation. Texture and constant-buffer lifetimes follow the existing frame fences. The CPU does not enumerate splats, rebuild patches, or scan source pixels during movement.

The CPU first clips each band's bounding rectangle to a conservative projection of the camera's view into the map plane. If the projected view covers the whole plane, this step falls back to the full band rectangle.

Every base height level also has a CPU min/max hierarchy, built once per asset revision. A rectangle query reads at most four hierarchy entries and encloses bilinear support, clamped borders, and sampling roundoff. Visibility traversal divides the band's lattice rectangle into at most 8x8 blocks. It rejects a node whose reference-height world box misses the spherical shell, then tests conservative rendered-height bounds against the same center planes used by the vertex shader. Fine detail bounds allow for both the compensated reference and the raw detail contribution. There is deliberately no upper screen plane: centers above the viewport can extend down into view. These tests work with a separate LOD origin and terrain transforms. Exact per-center tests remain in the shader.

Surviving blocks become column masks for up to eight row groups. Adjacent rows with equal masks merge into a strip. Each strip packs its surviving column indices into one integer in the constants; no candidate list, storage buffer, GPU readback, or compute pass is needed. The shader expands the compressed X index back to its original lattice position. Row/column order remains unchanged, including equal-depth overlaps. Textures and the pipeline stay bound across compatible strips rather than being rebound for every draw.

This is shell/view rejection, not terrain occlusion culling. Terrain hidden behind a hill still reaches the normal depth test. Height/color work is still repeated for a quad's four corners; sharing that work requires a separate measured expansion-path change.

The sandbox explicitly calls SetVSync(false) and SetFrameRateLimit(0). ezD3D12 checks DXGI tearing support at swap-chain creation and enables the matching creation/presentation flags when VSync is off. Automatic exclusive fullscreen switching was already disabled. Unsupported systems retain sync-interval-zero presentation. The conditions for the tearing path follow [Microsoft's DXGI documentation](https://learn.microsoft.com/en-us/windows/win32/direct3ddxgi/dxgi-present).

LOD doubling, one-meter overlap, coarse-to-fine ordering, selected-tile height filtering, and nearest final colors are retained. Procedural generation, async tasks, and exact DF2 material arithmetic remain future work.

## Reverse-Z depth

VS64 now uses its existing D32_FLOAT depth buffers in reverse: the camera maps physical nearPlane to depth 1 and farPlane to 0, depth clears to 0, and both mesh/terrain pipelines compare GREATER. The source/length sampling and flat per-splat depth model are unchanged. This improves floating-point depth precision at a distance; swapping the physical planes in DirectXMath is described in [Microsoft's projection documentation](https://learn.microsoft.com/en-us/windows/win32/api/directxmath/nf-directxmath-xmmatrixperspectivefovlh). The terrain view wedge unprojects depth 0 as the far plane.

ezD3D12 exposes generic PipelineDesc::reverseDepth and GraphicsContext::SetDepthClearValue, configured before initialization. Its defaults remain conventional depth for other library users. VS64 selects the reversed convention. A GPU test draws the farther of two surfaces first and verifies that the nearer one, separated by 1mm at 1km, wins.

Reverse-Z addresses depth quantization, not every overlap artifact. Each rectangle still carries its center's depth across its width and downward extension. On steep ground, neighboring flat rectangles can exchange which center is nearer as the camera moves. Resolving that geometric approximation would require a different per-pixel depth model; increasing nearPlane or applying arbitrary depth bias would not make those rectangles a continuous height surface.

## Validation

Debug and Release x64 builds pass. GPU tests check flat 8x8 splat coverage, terrain/mesh depth in both directions, source lifetime cleanup, zero raw lengths on a flat surface, expected slope peaks, compensated coarse lengths, and matching/mismatched selected tile borders. An isolated orthographic splat proves downward-only stretching: its top stays at row 116, its bottom moves from row 123 to row 170 with full-step reach, and its width stays eight pixels. Moving frames retain the same precomputed length textures. D3D12 reports no error/corruption messages.

Repeated 1920x1080 captures of the overview, standing-height view, 30cm view, and a flat colored plane are pixel-identical across static frames. This loaded-map rendering path uses no GPU readback. Procedural base-map gameplay feedback is a separate asynchronous service.

Before the depth-convention change, block rejection passed 23 pixel-identical 640x480 captures against the preceding production renderer and 47 against an otherwise identical renderer with block rejection bypassed. The current implementation passes 67 captures against a reference bypassing both block rejection and the map-plane view wedge. Cases include 8px/16px/32px/64px splats, steep camera angles and roll, separate LOD origins, map edges, odd 29x17 maps, negative/nonuniform terrain scales, changed radius/overlap, tiling, distance caps, and flat color gradients. The saved capture harness is tools/terrain_validation/capture_check.cpp. It enables the D3D12 debug layer when available and rejects error/corruption messages. The GPU depth/length tests also passed with the supported tearing creation flag and VSync toggled on/off.

tools/terrain_validation/height_bounds_check.cpp checks 24,000 deterministic rectangle queries against all covered source texels, including finite/wrapped bounds, multiple repeats, 1x1 and odd dimensions, negative coordinates, and rebuilds. It needs no GPU device. gpu_smoke.cpp also verifies periodic base/detail height/color sampling at signed seams and every base level, the radius cap and separate origin, and 1mm depth separation at 1km.

## Performance (2026-10-14)

Temporary timestamp-query harness, 1920x1080, dfd2, R0=4m, default 8px splats. Release medians of seven warmed frames, with GPU waits between samples to measure CPU/GPU separately. These are rendering costs, not full-game FPS; CPU preprocessing and initial upload are outside the warmed timings.

| View | CPU | GPU | Draws |
| --- | --- | --- | --- |
| Overview | 0.19ms | 0.68ms | 5 |
| Standing height | 0.32ms | 4.49ms | 15 |
| 30cm above reference | 0.31ms | 4.49ms | 15 |
| Moving 0.1m/frame | 0.33ms | 4.49ms | 15 |

These are the earlier direct-path measurements before block rejection. The preceding compute/compaction path measured about 0.42ms CPU and 2.57ms GPU while moving. Camera movement continues to avoid the old CPU patch-cache stalls. Length textures add resident storage and one-time CPU preparation work instead.

Block-rejection implementation before wrapping/reverse-Z, same 1920x1080 dfd2 fixture, with pipeline-statistics instrumentation as well as timestamps:

| Splat size / view | GPU before | GPU now | Current candidates | Current draws |
| --- | --- | --- | --- | --- |
| 16px overview | 0.238ms | 0.208ms | 123,640 | 13 |
| 16px standing | 1.209ms | 0.456ms | 550,795 | 51 |
| 16px 30cm | 1.213ms | 0.628ms | 795,307 | 62 |
| 16px moving | 1.209ms | 0.455ms | 559,563 | 53 |
| 8px standing | 4.778ms | 1.669ms | 2,222,295 | 52 |
| 8px moving | 4.783ms | 1.683ms | 2,250,360 | 52 |

For the sandbox's current 16px size, standing GPU work falls from 6,416,312 to 2,203,180 vertex invocations. Standing pixel invocations stay 4,291,231 and clipper output primitives stay 505,160; moving counters also match the baseline. Current CPU medians were 0.17ms overview, 0.29ms standing, 0.34ms at 30cm, and 0.26ms moving. More inexpensive draws are a measured win here because they avoid much more vertex shading. These costs exclude preparation, Present, and full-game frame pacing. Full counters are saved in tools/df2_analysis/spans/measurements.csv.

After adding wrap sampling and reverse-Z, with the sandbox closed to avoid competing GPU work, the same fixture measured 0.503ms GPU for standing finite terrain at 16px. Tiling with a 2000m radius submits more terrain: 755,980 standing candidates / 0.649ms GPU, versus 189,436 / 0.327ms at 32px. Candidate count scales almost exactly fourfold; pixel coverage and overlap mean GPU time need not scale by the same factor. These remain isolated render costs, not application FPS.

