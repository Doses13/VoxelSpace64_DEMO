# Plant textures

The sandbox uses real plant photographs and scans at **32 × 32 texels per tile**. Keep point sampling and cutout alpha when adding plants. The uncompressed RGBA8 strip is 384 × 32 and requires no image library at runtime. Building VoxelSpace64 places it next to the shaders.

## Source photographs

The source pages identify these assets as CC0. The meshes in the engine are original. Only texture samples were used.

| Tile | Source | Source JPEG files |
| --- | --- | --- |
| Coconut trunk | [Palm Tree Bark, Dimitrios Savva and Rico Cilliers](https://polyhaven.com/a/palm_tree_bark) | palm_tree_bark_diff_1k.jpg |
| Frond | [Palm detail, icon0com](https://pxhere.com/en/photo/1582755) | 1582755.jpg |
| Hibiscus foliage and tree canopy | [Island Tree 01, Poly Haven](https://polyhaven.com/a/island_tree_01) | island_tree_01_leaves_diff_1k.jpg and corresponding alpha |
| Orange bloom | [Hibiscus rosa-sinensis](https://pxhere.com/en/photo/833856) | 833856.jpg |
| Stamen | [Orange hibiscus close-up](https://pxhere.com/en/photo/590152) | 590152.jpg |
| Shield leaf and stalk | [Calathea Orbifolia 01, Poly Haven](https://polyhaven.com/a/calathea_orbifolia_01) | calathea_orbifolia_01_diff_1k.jpg and corresponding alpha |
| Fern | [Fern 02, Poly Haven](https://polyhaven.com/a/fern_02) | fern_02_diff_1k.jpg and corresponding alpha |
| Wet and dry tufts | [Grass Medium 01, Poly Haven](https://polyhaven.com/a/grass_medium_01) | grass_medium_01_diff_1k.jpg and grass_medium_01_dry_diff_1k.jpg |
| Hardwood | [Island Tree 01, Poly Haven](https://polyhaven.com/a/island_tree_01) | island_tree_01_branches_diff_1k.jpg |

## Rebuilding the atlas

This optional authoring step requires Node and `jpeg-js`. Place the 1K JPGs and the 1200-pixel-wide PxHere previews in one directory. For an alpha map replace `_diff_` with `_alpha_` in the filename. Run `node tools/bake_flora.cjs <source-directory>` from the repository root and rebuild the project. The baker samples the UV rectangles, shapes the frond silhouette, isolates the petals and groups scanned leaves into a branch card. Recheck UV coordinates if replacing a source. Match the tile order to `FloraModels::Tile`.
