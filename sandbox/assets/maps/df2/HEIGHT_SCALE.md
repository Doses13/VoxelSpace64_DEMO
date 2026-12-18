# Source elevation scale in meters

2026-10-12. Confirmed from 0046EB30 pseudocode and assembly, and world-space terrain queries 0046E870 / 0046E950.

The base terrain loader applies a wrapped 3x3 filter to the source height bytes:

```
2 3 2
3 9 3
2 3 2
```

Let W be the weighted sum of those nine source bytes (weight sum 29). The stored 16-bit base elevation before detail-related adjustments is:

```
height_u16 = (W * 256 * 2259) >> 16
height_meters = height_u16 / 512
```

The 256 factor is confirmed by the assembly's diagonal term shifted by 9 (weight 2 times 256) and orthogonal/center term multiplied by 3 then shifted by 8. An earlier DF2 analysis note used 512 for the overall weighted sum; that would double the actual source conversion and is corrected here.

World-space query 0046E870 interpolates the internal height and returns it multiplied by 128, in 16.16 world units. Dividing by 65536 units per meter gives height_u16 / 512 meters. This is consistent with the manual's half-meter water-height settings and their conversion to world units.

For a constant source patch (all nine samples have the same byte value):

| Source byte | Internal elevation | Meters |
|---|---|---|
| 0 | 0 | 0 |
| 64 | 16377 | 31.986328125 |
| 128 | 32755 | 63.974609375 |
| 255 | 65255 | 127.451171875 |

Thus the practical source scale is approximately 0.5 meters per byte step, or about 127.5 meters from black to white. The exact constant-white result is 127.451171875m due to the fixed-point reciprocal and truncation. A white pixel surrounded by darker pixels is lower because filtering happens before height conversion.

For a first renderer without DF2 preprocessing, height_meters = source_byte * 0.5, equivalently normalized_height * 127.5, is a suitable approximation. Height textures must be sampled as numerical data rather than sRGB color. Height/color orientation must match.

The loader subsequently adds detail-dependent terms, and close-range detail construction adjusts and adds detail elevations. These results establish the base-source black/white range, not absolute limits on the final detailed terrain surface. No special black/white sentinel branch occurs in 0046EB30.
