# DF2 screen coverage, LOD stages, and wrapping

2026-10-12 investigation. Runtime addresses refer to DF2-runtime, not packed EXE offsets. New selected pseudocode/assembly evidence is retained in tools/df2_analysis/lod.

## Screen coverage

00490729 and the level-zero kernel retain traversal and screen-row state per adjacent pixel pair. The coarse kernel writes a 64-bit pair of color pixels and a pair of depth values, then moves upward by a patched framebuffer row stride while updating projected-height state. A sample therefore contributes visible vertical coverage, not an independently rasterized square point sprite with one fixed diameter. The two-pixel width observed here is a kernel processing grouping, not a world-space terrain-cell size.

Ordinary perspective projects a camera-space point at depth z with vertical position proportional to focal_length_pixels * height_relative_to_camera / z. This is a useful model for a new renderer, not a claim that the original assembly implements that exact floating-point expression. Terrain slopes, sampling interval, and the already-covered screen boundary determine how much additional span a sample fills. The original kernels use fixed-point incremental equations and operand patching; their precise projection/depth equations remain unresolved.

## Number of stages versus pyramid levels

00472440 explicitly constructs near descriptors with levels descending from the near-detail setting to 1. It then constructs nine base descriptors with levels 0 through 8. 0044F8D0 supplies a near-detail setting of 6 with Turbo off and 4 with Turbo on. Therefore this path configures 15 stages normally and 13 with Turbo, with visibility and distance settings able to terminate traversal earlier.

Do not call those counts 15 or 13 independently measured distance thresholds. The number of allocated image levels is also a different measure: the base map allocator creates ten levels, 1024 through 2 pixels per side, while the normal projection setup explicitly configures nine base stages, 1024 through 4.

Near descriptors use scale 1 / 2^level; coarse descriptors use 2^level. Projection-related descriptor values include viewport +0x50 multiplied by these scales and divided by one of two setup inputs. Fixed-point conversion multiplies by 65536. Another coarse descriptor quantity uses 0.8 * 2^level. These observations show scale-dependent setup, not established world distances or meters. The setup is rebuilt when viewport/projection inputs or near-detail settings change. Mapping every descriptor field and both inputs remains necessary before reporting exact distance boundaries.

## Detail transition

0047180E dispatches marked near descriptors through 004707B0, then calls 00472290 before dispatching base descriptors through 00470900. 004707B0 uses a generated detail-patch buffer selected by detail level. 00471C00 constructs 2^level by 2^level patches from surrounding base samples plus selected detail imagery.

Normal configured sampling sequence is therefore:

    detail patches: 64, 32, 16, 8, 4, 2 samples per base-cell patch
    base stages: level 0, 1, 2, 3, 4, 5, 6, 7, 8

With Turbo, detail stages start at 16 instead of 64. This sequence describes configured detail resolutions, not distances in meters or guarantees that every stage runs.

Level zero is not a completely separate detail-free kernel: 00470900 calls 00472380 and 00490A79 for level zero, while higher base levels call 00490729. 00472380 builds per-tile tables from the one-sample detail color/alpha levels. That establishes a reduced detail contribution at the base-resolution boundary. It would be inaccurate to say all detail simply switches off at one LOD number.

## Reduction filters

Coarse base height levels use a wrapped 3x3 maximum-height reduction. Their associated color filter sorts the highest three elevations, weights those colors more strongly, and uses lookup tables. Detail color/alpha are reduced separately, with 2x2 filtering in 0046D970; the exact detail-height max path still needs a cleaner reconstruction. Stage dispatch also changes sampling/projection parameters. LOD is therefore more than skipping source samples.

## Map wrapping

00471C00 masks neighboring base coordinates with 0x3ff (1023). The kernels build masks derived from 0x3ff >> base_level. That is evidence of repeating terrain sampling at map boundaries, including wrapped neighbor accesses. It does not imply unlimited rendering distance: the traversal still has visibility and distance stopping conditions. Objects placed by a mission are separate from terrain sampling; this evidence does not show that objects repeat.

A new implementation can retain unbounded world positions while wrapping only sample indices. For signed integer cells use ((coordinate % 1024) + 1024) % 1024. Compute floor before wrapping continuous positions so negative coordinates behave consistently. The world-space repeat period is map_width * chosen_cell_spacing, not automatically 1024 meters. Match color and elevation wrapping and orientation.

## Base-only first iteration

The exported height.png and color.png are sufficient for a first renderer. Choose explicit cell spacing, height scale, finite draw distance, and a camera projection. Use one source resolution and one sampling strategy. Preserve height as numerical data without sRGB conversion, wrap both maps consistently, and do not load detail selection/atlases yet. Choose explicitly between source orientation and reversed rows in both maps.

For a DF2-inspired column/span prototype, walk outward along each view column, project terrain height, fill newly visible vertical spans, and record compatible hit depth. Fixed sampling initially is sufficient to establish the image; later add the pyramid and distance bands. This simple column formulation needs deliberate camera assumptions and is not automatically correct for arbitrary camera roll. Alternatively a regular heightfield triangle mesh lets the existing rasterizer handle projection/depth; it is a different implementation but a useful way to validate imported assets.

No engine rendering code changed in this investigation.
