# DF2 span rendering and VS64 splat cost

Investigation: 2026-10-14. DF2-runtime program 00001000.bin, captured unpacked code at its original runtime addresses. Ghidra was opened with `-readOnly -noanalysis`; the project and game files were not saved or patched. ExportSpanKernels.java reproduces the four assembly-range exports in this folder. Some operands in this snapshot are self-modified at runtime, so placeholder immediates must be interpreted through their patch sites.

## What the assembly establishes

- **004902FE, near-detail kernel:** receives a context pointer, obtains an array of 0x38-byte per-column records at context +0x44 and a count at +0x48. It skips records marked finished at record +0x08 (004903F5–004903FC). The dispatcher 004707B0 passes a column count derived from a screen-width range divided by two.
- **004904F6–0049055B:** compares a cached sample tag and calls 00471C00 on a mismatch. The separately exported 00471C00 constructs the selected detail patch from base height/color and tile data. Thus expensive near-detail composition is reused on demand; it is not four independent atlas compositions for every terrain quad.
- **004905A8–00490615:** compares sample elevation with projected/ray state, writes paired color and depth values, subtracts a patched framebuffer row stride from the output cursor, updates sampling state, and loops. The loop stops from height/range/coverage conditions. There is no independent rectangle-length lookup here.
- **0049066A–004906B8:** writes the progressed state, output cursor, and completion flag back into the per-column record for subsequent stages.
- **00490729 and 00490A79:** coarse and finest base/material kernels have the same finished-column checks and persistent state. For example, 00490932 and 0049093C write 64-bit color/depth pairs; 00490947 advances the screen cursor by the patched row stride. Near and coarse paths share the stepping helper at 00490E8D.
- **00490E8D:** advances map/ray coordinates in larger steps, compares height against ray state and range, then backs up one coarse step and restores finer increments. This is evidence of sample-search acceleration, not a constant splat height.
- **0047180E:** the stage traversal runs near stages and then coarse stages, and can stop when a kernel reports completion. Its assembly is already saved under ../lod.

The supported interpretation is a stateful, staged column/heightfield renderer with paired-pixel output and span filling. Exact fixed-point projection, camera orientation handling, and all stepping semantics remain incompletely reconstructed. It would be inaccurate to label this a fully recovered classic Voxel Space algorithm or claim exact equations from the placeholders.

The visible elongated marks can resemble long splats. The important distinction is that the renderer advances its coverage cursor and skips completed columns, instead of sending overlapping long quads through a general rasterizer. This evidence does not support a per-terrain-texel splat-length texture or an unconditional fixed-length rectangle.

## Controlled VS64 measurements

Temporary instrumented Release harness, dfd2, 1920x1080, R0=4m, eight-pixel splat width. GPU timestamps and D3D12 pipeline statistics cover the terrain frame. Medians use seven warmed frames; waits between samples isolate CPU/GPU measurements. This is not a full-game FPS measurement. Pipeline-statistics instrumentation makes the baseline slightly higher than the earlier timestamp-only run.

Each shader variant lives in its own temporary executable/shader directory. Production shaders, engine code, source assets, and settings were not changed. Fixed variants remove only the length-map/endpoint extension and retain the original square top. Their total heights are 1x, 2x, or 4x the width. The bottom variant extends every accepted splat to at least NDC -1. Timing tests do not establish that a chosen fixed height gives adequate visual coverage.

| Standing view | GPU time | Vertex invocations | Pixel shader invocations |
| --- | --- | --- | --- |
| Current length maps | 4.78ms | 24.19 million | 3.97 million |
| Square, no extension | 4.03ms | 24.19 million | 3.91 million |
| Fixed 2x height | 4.03ms | 24.19 million | 4.07 million |
| Fixed 4x height | 4.03ms | 24.19 million | 4.35 million |
| Extend to screen bottom | 41.78ms | 24.19 million | 15.02 million |

Removing the stretch calculation saves roughly 16% here. It leaves most of the cost intact: approximately 6.05 million candidate centers, each invoking the vertex shader four times. Increasing height further creates substantial overdraw. Pixel shader invocations are a GPU counter, not a count of unique visible pixels; clipper output primitives likewise do not mean unoccluded terrain.

## Small candidate-rejection prototype

An isolated renderer object retains the already-prepared common reference heights and bounds only the small negative-density bands. It rejects a whole band if a conservative world-space height box cannot intersect its outer sphere. There is no moving patch cache or per-splat CPU processing. The prototype is single-terrain diagnostic code, not a production implementation.

Moving 0.1m/frame:

- Original: 6,046,947 candidates; 24,187,788 vertex invocations; 15 draws; 4.78ms GPU.
- Height-bound prototype: 4,142,307 candidates; 16,569,228 vertex invocations; 10 draws; 2.77ms GPU.
- Pixel shader invocations stayed at 3,964,013, and clipper output primitives stayed at 2,023,532. This indicates the removed work was rejected geometry in this view; it is not a general proof of image equivalence for all cameras/maps.
- Measured CPU time stayed around 0.3ms.

This is stronger evidence for reducing candidate submission than for replacing length maps alone. A production version should keep bounds per terrain and per asset revision, cap fine-level query work or use hierarchical metadata, and verify image equality plus transformed/separate-origin cases. World-anchored centers and ordinary mesh depth testing can be retained. Large-scale occlusion rejection would be a separate optimization; reproducing DF2's screen-column traversal would be a different renderer.

Full standing/moving counters are in measurements.csv. Shader and renderer experiments remain in the local temporary vs64-span-experiment folder; only the analysis evidence and results are added to this repository.

## Follow-up: current sandbox's 16-pixel splats

The sandbox now explicitly selects 16px splats, whereas the earlier measurements used the engine's 8px default. A repeat of the same isolated Release harness at 1920x1080, with 16px splats and the original length shader, measured:

| View | Current GPU | Height-bound prototype GPU | Current centers | Prototype centers |
| --- | --- | --- | --- | --- |
| Overview | 0.238ms | 0.238ms | 228,585 | 228,585 |
| Standing | 1.209ms | 0.790ms | 1,604,078 | 1,040,878 |
| 30cm above reference | 1.213ms | 1.041ms | 1,602,286 | 1,377,262 |
| Moving 0.1m/frame | 1.209ms | 0.790ms | 1,603,310 | 1,040,366 |

For standing/moving, this removes about 35% of candidates and GPU time. CPU recording stayed approximately 0.24-0.30ms. The standing pixel-shader counter remained 4,291,231 and output-primitive counter remained 505,160; moving counters likewise matched exactly. These counter comparisons still do not prove image equivalence across maps/cameras. No engine or sandbox rendering behavior was changed.

Recommended next implementation: retain conservative, hierarchical reference-height bounds per terrain revision, reject empty density bands and then groups of lattice centers before drawing, and batch the surviving regions. Include the existing downward extension when doing screen-space bounds tests. The small prototype only rejects whole negative bands and is not that complete system. Avoid rebuilding detail patches or enumerating individual splats on the CPU. A later expansion-path experiment could share height/color work among a splat's four corners, but its added pass or shader-stage cost must be measured. Normal depth rejection already limits pixel shading; it does not prevent the preceding vertex invocations.

The measured GPU costs cover the instrumented render commands and exclude initial asset preparation, presentation, and whole-game frame pacing. A 1000fps target allows 1ms for a complete frame, so these numbers are not a promised application frame rate or a measured DF2 comparison.

## Production implementation: hierarchical block rejection

The follow-up implementation is now in terrainRenderer.cpp, with per-terrain/per-revision min/max metadata for every base level, shell and conservative center-view tests, and up to 8x8 blocks per band. Surviving column masks merge into strips that preserve the original candidate order. Only the strip constants change; there is no moving detail cache, per-splat CPU loop, terrain compute pass, or additional terrain GPU buffer. The VS unpacks column indices from constants. Compatible draws reuse texture bindings. The sandbox disables VSync and its frame limiter, and ezD3D12 supports DXGI's optional tearing path.

At 16px/1080p, standing candidates fall from 1,604,078 to 550,795 and GPU time from 1.209ms to 0.456ms. Moving is 559,563 candidates / 0.455ms, versus 1,603,310 / 1.209ms. Pixel and output-primitive counters match. CPU medians remain about 0.26-0.34ms for the close/moving fixtures. The 8px standing case improves from 4.778ms to 1.669ms.

Both configurations build. Validation includes 23 identical captures against the previous production renderer, 47 against an unculled reference (including odd maps and terrain transforms), 8,000 conservative bounds queries, and the existing GPU depth, downward-length, lifetime, and resident-resource checks with no D3D12 errors. See ../../../VoxelSpace64/TERRAIN.md and ../../terrain_validation. Hill occlusion rejection and sharing per-center work across quad corners remain subsequent optimizations; they are not implemented by these bounds tests.
