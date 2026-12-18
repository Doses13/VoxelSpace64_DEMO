# DF2 ground detail: recovered behavior

Investigation: 2026-10-12, unpacked DF2-runtime executable. This document distinguishes observed operations from suggested engine behavior. It is not a complete renderer reconstruction.

## Asset layout

All 18 exported terrains have 1024×1024 base elevation/color maps and a 1024×1024 byte selection map. Each also has a 64×16384 color strip and matching height strip: 256 consecutive 64×64 tiles. Their square exported atlases use the original source tile IDs, arranged in 16 columns. No unused tiles are omitted.

The exported selection PNG stores palette indices, not the palette colors. Its byte value chooses a source detail tile. A CAL resource supplies ordered character names and raw integer values. The CAL may contain more entries than the 256 image tiles; these extra entries are preserved, not interpreted as extra image tiles. Physical units and the complete character/material semantics are not yet established.

## Loading and tile compaction: 0046ED60, 0046E2A0, 0046F680

0046ED60 loads and vertically reverses the base maps and byte selection map. It then invokes 0046E2A0 before loading detail imagery.

0046E2A0 counts all 256 possible selection IDs, builds a compact index for only the IDs actually used, in ascending source-ID order, and rewrites the in-memory selection map to those compact indices. It allocates per-used-tile buffers at sizes 1, 2, 4, 8, 16, 32, and 64 samples per side for color, alpha, and detail elevation. For example, dfd2 uses 177 of its 256 source tiles. This is a memory optimization, not a change in the selection map's conceptual meaning.

0046F680 iterates the source strips, loading only used tiles into the compact buffers. It vertically reverses rows inside each loaded 64×64 tile. It extracts the original color high byte into a separate alpha map, then performs packed channel preprocessing, including weighting color by alpha. The high byte of the internal color buffer is subsequently repurposed; it is not simply the source TGA alpha.

The export does not perform compaction or preprocessing. metadata.json includes the used source IDs and source-to-runtime compact index mapping, so a future implementation can optionally reproduce that optimization. The original TGA/PCX files are retained for auditing image orientation and decoder behavior.

## Generated detail LOD: 0046D970

This routine reduces the 64×64 detail buffers down through smaller levels. Color and alpha reductions use neighboring 2×2 samples. The alpha average includes integer rounding. The height reduction retains the maximum of four neighboring samples, confirmed by saved assembly at 0046DB50–0046DB90: four bytes are copied into the local array and compared before the maximum is stored. The decompiler's incompletely reconstructed local array should not be copied literally.

These are generated levels, not additional files hidden in the archive. This detail pyramid is separate from the generated 1024→2 base-terrain pyramid described in the earlier terrain investigation.

## Close-range patch construction: 00471C00

The routine derives a base cell from fixed-point horizontal coordinates using a 22-bit shift. Neighbor indices wrap with a 1023 mask. It fetches four base height/color samples surrounding the cell and uses the cell's selection ID to choose a detail tile.

The requested detail level determines a patch resolution of 2^level. The routine interpolates height between the four base corners with half-step sample offsets, then adds the selected detail elevation samples. The source detail byte is multiplied by 0x4000 in its intermediate height calculation; the base height uses 0x2000. Corner calculations also compensate using a per-tile scalar from the detail-height tables. Those constants are evidence about relative fixed-point arithmetic, not established world-space units.

Follow-up (2026-10-14): the first loop of 0046E0F0 adds twice the selected tile's coarsest detail-height byte to every base height, before building the coarse base pyramid. The coarsest byte is the tile maximum from the 2x2 maximum reductions. In 00471C00 the corner expressions undo twice that scalar before interpolation, then add the finer raw detail samples. The decompiler's `0x7fffe` multiplication in some corners has the same low fixed-point effect as subtracting two after the subsequent `0x2000` multiplication. A consistent engine approximation is therefore coarse = original base + selected maximum, fine = interpolated original base + raw detail. Subtracting each tile's maximum only from detail, while leaving the coarse base uncompensated, shifts neighboring tiles by different amounts and can create a grid.

For color, it interpolates the four base colors across the patch, then combines each interpolated base value with preprocessed detail color and a complementary alpha term. The key conceptual structure is:

    base surface = interpolated coarse height and color
    detailed height = adjusted base height + local detail elevation
    detailed color = weighted base color + weighted detail color

The color path is consistent with alpha-weighted detail over the interpolated base. Do not use the exported RGB as already-premultiplied color: the exporter retains original unprocessed RGBA. Exact MMX scaling, rounding, channel transfer tables, compensation, lighting, and clamp behavior remain to be reconstructed for pixel-identical results.

The selection ID is fetched from the base cell, not blended as a color across four neighbors. Use an integer/point lookup for IDs in a new engine. The interpolation of base height/color is a separate operation.

## Relationship to distance and Turbo

The terrain renderer prepares near-detail stages and coarser terrain stages. The normal entry chooses a near-detail setting of 6 with Turbo off and 4 with Turbo on. This establishes that the setting changes terrain work/detail, but it does not establish an exact screen-space distance threshold or a world-units-per-detail-texel value.

## Safe first implementation in VS64

Load the selection map as integer data, and the detail color/height as a texture array of 64×64 layers (or sample strictly within each square-atlas tile). Keep source IDs initially; compaction is optional. Interpolate base terrain height/color independently, sample the chosen detail tile, and add height detail with an exposed scale while implementing alpha-weighted color blending. Match elevation and color orientation together.

That would be an approximation inspired by recovered behavior. Before claiming a faithful recreation, establish world spacing, height preprocessing/compensation, tile coordinate phase, LOD selection, and exact blend arithmetic. Avoid automatically generating GPU mipmaps across the entire square atlas: neighboring tiles are unrelated and must not mix.

## Saved evidence

Selected fresh pseudocode and assembly listings for the compaction, detail loading, detail reduction, and patch construction routines are saved under tools/df2_analysis/detail in the engine repository. They were exported in a read-only Ghidra session; original game files and engine rendering code were not changed. Function addresses are runtime virtual addresses, not offsets in the packed executable.
