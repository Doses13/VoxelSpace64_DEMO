# Delta Force 2 terrain assets

18 terrain sets, including base maps and close-range detail, exported from the local game's `Df2.pff` and `Terrains.pff` archives. The source game files were opened read-only.

Each terrain ID folder contains:

- `height.png`: 1024×1024 grayscale PNG containing exact original 8-bit elevation sample values. Read the channel as data, without sRGB conversion. Values are not world-space heights.
- `color.png`: 1024×1024 RGB PNG decoded from the base color resource. Original JPEG compression remains; exporting to PNG adds no further loss.
- `terrain.trn`: original terrain settings, including references to detail assets.
- `metadata.json`: source archive/resource names, hashes, dimensions, display name, settings, and orientation notes.
- `detail_selection.png`: exact 1024×1024 byte tile IDs; point sample as integer data.
- `detail_color_atlas.png`: 1024×1024 RGBA atlas containing all 256 original 64×64 detail tiles.
- `detail_height_atlas.png`: matching atlas of original 8-bit detail elevations.
- `detail_alpha_atlas.png`: the detail color's alpha channel, separately accessible as byte data.
- `detail_characters.json`: parsed original CAL entries, with their raw numeric values.
- `detail_sources/`: original detail PCX, TGA, and CAL resources, preserved byte-for-byte.

`index.json` lists every terrain. Folders use unique terrain IDs because many original display names are duplicates.

Base images and the selection image retain source top-left orientation. DF2 vertically reverses those maps during loading. If matching the game's coordinates, reverse rows of all three together. The detail loader reverses rows within individual 64×64 tiles, not the entire strip; never invert the whole square atlas. Tile ID `i` is at atlas tile column `i % 16`, row `i // 16`. The exporter preserves source IDs rather than applying the game's used-tile compaction.

These are source assets: smoothing/scaling, material offsets, lighting, alpha weighting, and LOD generation have not been applied. Detail alpha is terrain blending data; using it as ordinary surface transparency would be incorrect. Read height, selection, and alpha as data without sRGB conversion. Use texture arrays or clamp/filter within each tile to prevent neighboring atlas tiles bleeding together. See `DETAIL_RENDERING.md` for traced behavior and remaining unknowns.

The reproducible exporter is `tools/export_df2_maps.py` in the repository root and requires Python with Pillow:

```powershell
python tools/export_df2_maps.py 'C:\Users\shygu\source\repos\DF2_DECOMP_WIN11PORT\Delta Force 2' sandbox/assets/maps/df2
```

The exporter validates archive entries, dimensions, height encoding, selection IDs, exact PNG pixel round trips, and reconstruction of every detail tile from the square atlases. The game and engine code are unchanged.
