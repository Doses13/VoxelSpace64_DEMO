# Base map scale

Follow-up investigation, 2026-10-12.

The world-space terrain queries 0046E870 and 0046E950 derive base-map coordinates using `(x >> 16) & 1023` and `(y >> 16) & 1023`, and use the low 16 bits for interpolation between neighboring samples. This indicates one base sample per integer world-coordinate unit in the 16.16 query coordinate system.

The local DF2MED.PDF, page 2, states that editor XY coordinates are meters. Page 3 documents water-height settings in half meters. The terrain parser 0046F9B0 stores water_height as integer input shifted left by 15, consistent with 65536 world units per meter. Together with the terrain query evidence, the recovered scale is 1 meter per base-map sample, and a 1024-meter wrapping period per horizontal axis.

Therefore the exported 1024x1024 base height and color maps represent a repeating 1024m x 1024m terrain tile: 1.024km per side. It is the base tile, not a bound on camera travel or a statement that all missions occupy the entire tile. Each base mip covers the same area: level 1 has 2m spacing, level 2 has 4m spacing, and level 8 has 256m spacing.

The renderer's 22-bit shifts must not be interpreted directly as 64m base cells. Rendering and world-query paths use different coordinate representations; recovering physical scale requires following the world-coordinate conversion, not assuming that an inner-loop fixed-point shift directly encodes meters.

This establishes horizontal base-map spacing. Exported height byte values still need their documented preprocessing before being treated as faithful in-game vertical elevations. Detail interpolation and exact screen-projection units remain separate questions.

Evidence: the local game editor manual and saved pseudocode/assembly for 0046E870, 0046E950, and 0046F9B0 in the DF2 analysis exports.
