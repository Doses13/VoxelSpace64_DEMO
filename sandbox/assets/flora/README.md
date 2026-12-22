# Plant textures

The sandbox uses real plant photographs and scans at **32 × 32 texels per tile**. Keep point sampling and cutout alpha when adding plants. The uncompressed RGBA8 strip is 672 × 32 and requires no image library at runtime. Building VoxelSpace64 places it next to the shaders.

At startup, `ExpandAtlas` in [floraModels.h](../../../VoxelSpace64/floraModels.h) appends a 32 × 32 Monstera tile to make a 704 × 32 GPU atlas. It samples the Calathea shield photograph through a split, perforated silhouette. The shader uses the green channel for leaf detail and applies the colony color. The distant forms use the same cutout. Keep `FileWidth` in sync with the baker and `Width` with the shader UVs.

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
| Stones | [Rock Boulder Dry, Poly Haven](https://polyhaven.com/a/rock_boulder_dry) | rock_boulder_dry_diff_1k.jpg |
| Banana skin | [Bananas, Alexander Shulha](https://polyhaven.com/a/bananas) | bananas_diff_1k.jpg |
| Fan foliage | [Pachira Aquatica 01](https://polyhaven.com/a/pachira_aquatica_01) | pachira_aquatica_01_leaves_diff_1k.jpg and corresponding alpha |
| Petals | [Heliophila](https://polyhaven.com/a/flower_heliophila) | flower_heliophila_diff_1k.jpg and corresponding alpha |
| Golden flower | [Gazania](https://polyhaven.com/a/flower_gazania) | flower_gazania_diff_1k.jpg and corresponding alpha |
| Wide fern and split blade | Fern 02 and Calathea Orbifolia 01 above | Alternate crops |
| Pineapple rind | [Pineapples at market](https://pxhere.com/en/photo/1039610) | 1039610.jpg |
| Mango skin | [Ripening mangoes](https://pxhere.com/en/photo/975719) | 975719.jpg |

## Rebuilding the atlas

This optional authoring step requires Node and `jpeg-js`. Place the 1K JPGs and the 1200-pixel-wide PxHere previews in one directory. For an alpha map replace `_diff_` with `_alpha_` in the filename. Run `node tools/bake_flora.cjs <source-directory>` from the repository root and rebuild the project. The baker samples the UV rectangles, shapes the frond silhouette, isolates the petals and groups scanned leaves into a branch card. Recheck UV coordinates if replacing a source. Match the tile order to `FloraModels::Tile`.
