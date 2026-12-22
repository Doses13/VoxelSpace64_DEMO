# Exploring Archipelago V2

Build `VoxelSpace64.slnx` for x64 and run the sandbox from the repository root.

| Launch | Generator | F1 save beside the executable |
| --- | --- | --- |
| `.\x64\Release\sandbox.exe` | V2, starting on the beach at 07:00 | `spawn-v2-rivers.txt` |
| `.\x64\Release\sandbox.exe --v1` | Classic, using the original preset and tour | `spawn.txt` |

For Visual Studio, set the sandbox project's **Debugging → Command Arguments** to `--v1` for Classic. Clear that field to return to V2. Debug and Release each have their own saves.

## A short field trip

**F3** returns to the strand and resets the tour. **F4** advances one stop at a time and switches to flight. It preserves the clock. Hold **F7** until midmorning for light on the main falls, then use **F8** to pause the clock. **Home** sets up a sunset on the west coast.

| F4 press | What to look for |
| --- | --- |
| 1–3 | Three stepped plateaus, the western plain and the eastern hill belt. Try landing on a broad shelf. |
| 4–5 | Broken summit and a volcanic peak near the coast. |
| 6–8 | Great lake, giant rainforest and the view between the trunks. |
| 9–12 | Eastern gorge, west confluence, lake fork and flower colonies at water level. |
| 13–14 | Two waterfall lips and the plunge pool below them. |
| 15–17 | East estuary, western headland and flowering hibiscus on the strand. |
| 18–19 | Ruby Monstera and pineapple clearing. Press **F5** at either stop and walk through the leaves to test contact. |

The bookmarks in [archipelagoV2.h](archipelagoV2.h) are camera positions recorded for seed 12345. No terrain shader reads them. A different seed, spacing or scale moves the geography. Recheck the tour and the saved spawn after making those changes.

## Where to make changes

1. [archipelagoV2.h](archipelagoV2.h) constructs a `TerrainGenerator` with `TerrainShaderSet::ArchipelagoV2`. The one-argument constructor still selects Classic. Give each terrain its own generator. Switching the generator on a terrain invalidates the resident maps. Updating its settings goes through the existing revision system.
2. [ArchipelagoV2.hlsli](../VoxelSpace64/ArchipelagoV2.hlsli) locates the region, parent or satellite and a rotated local coordinate system. The two components of `q` measure metres across the range and downstream. The same seed and world coordinates drive land, rain and forest openings at every level of detail.
3. [ArchipelagoV2DepthCS.hlsl](../VoxelSpace64/ArchipelagoV2DepthCS.hlsl) builds a low coastal plain, raises a mountain spine and optional mesas, then cuts a watershed and pond basins. `Scarp` blends ramp and steep approaches. `Jointed` overlaps bevelled rectangular blocks at two scales. `Bank` keeps the walking margin shallow before joining the original ground.
4. [terrainGeneration.cpp](../VoxelSpace64/terrainGeneration.cpp) chooses the depth and color pipelines. Its visual tile dispatch and one-metre walking-map export use the same depth shader. Only the visual pass adds material detail. Water has a separate surface height. Dry ground can still carry a nearby lake level, so compare bed against water when testing submersion.
5. [ArchipelagoV2ColorCS.hlsl](../VoxelSpace64/ArchipelagoV2ColorCS.hlsl) and [ArchipelagoV2FloraCS.hlsl](../VoxelSpace64/ArchipelagoV2FloraCS.hlsl) compile the shared color and scatter code with V2 enabled. [TerrainBiomes.hlsli](../VoxelSpace64/TerrainBiomes.hlsli) keeps habitat, tree size and cliff cover consistent at distance. [terrainFlora.cpp](../VoxelSpace64/terrainFlora.cpp) selects the matching models, cards, contacts and shadow resources. [floraModels.h](../VoxelSpace64/floraModels.h) builds the denser flowering shrubs and the hanging spans between hardwood branches.

## Tuning the preset

| Goal | First edit | Watch for |
| --- | --- | --- |
| More large islands | Raise `landCoverage` from 0.39 | It sets a probability per region and affects satellite density. It does not specify an area percentage. Zero gives ocean. |
| Change island size | Adjust `maxIslandRadius` and `islandSpacing` together | `IslandAt` caps the radius at 9,440 m or 33.5% of spacing, whichever is smaller. `Landscape` places all land inside 1.27 radii, so any two coast points are at most 23,977.6 m apart. This includes the curved headlands. |
| More plateau districts | Raise `terraceStrength` from 0.78 | This is a probability. Adjust the three `Scarp` calls inside the mesa block for level heights and setbacks. The waterfall table has separate control. |
| Taller hills or peaks | Change `hills`, `ridgeStrength`, `volcanoChance` and `craterDepth` | The hill belt, main massif and volcanic cones have separate footprints. `FromSummit` also locates the gentler shoulder and its clearings. V2's cloud base is 3,550 m in [atmosphere.cpp](../VoxelSpace64/atmosphere.cpp). |
| Larger wet forests | Widen `OldGrowth` in [ArchipelagoV2.hlsli](../VoxelSpace64/ArchipelagoV2.hlsli) | This mask affects stand composition, clearings, tree density and mature height together. `StandMix` specifies palm, fern and open flowering woodland. Its remaining weight goes to hardwoods. |
| Different lakes | Adjust `lakeMinRadius`, `lakeMaxRadius` and `lakeChance` | `LakeDistrict` can place a large basin and small satellite pools. `LakeArm` connects tributary and overflow lakes to a river. Each feature also has a local size limit. |
| More open banks | Raise the two noise thresholds in `RiverCover` | Change the bench width in `Outlet` for more actual walking space. A wider bank also needs a wider evaluation margin. |

## Rivers and navigation

On rainy islands selected for drainage, `Watershed` starts at a high lake and descends through two falls. Above a 4,650 m nominal radius it adds a feeder and a lower lake fork. `FlankRiver` adds a second catchment above 4,500 m and a third from 6,800 m. Their lower reaches widen after the confluence. Both side routes reach inland without crossing a waterfall. On the main river, the plunge pool marks the upstream limit of travel from the sea.

Each branch is evaluated in the winding channel's local frame. Its signed bank distance competes with the trunk and lake distances. The shader uses their minimum and one shared water level, avoiding a wall or seam at the join. Only the lower stage tapers into the ocean. These shapes define potential boat routes. They do not simulate current, boats or hull clearance.

## Plant variants and distance

V2 grows three mesh forms per living plant. `Habit()` changes branching, spread and leaf lift. `FloraCS` shuffles the form order in world-space groups of three cells. The approximate one-third reference budget per draw relies on this grouping. Keep it in sync with [terrainFlora.cpp](../VoxelSpace64/terrainFlora.cpp) if you change the selection rule. Forms share the photo atlas and keep matching shadow geometry, trunk contacts and distant cards where supported. The 52 draws per form include proxies and baked cards.

**Monsteras** share the layer 3 grid with rosettes. In [FloraCS.hlsl](../VoxelSpace64/FloraCS.hlsl), `colony` controls patch size and `ruby` selects a warm or cool family. The palette endpoints live in `MonsteraTint` in [FloraVS.hlsl](../VoxelSpace64/FloraVS.hlsl). Both the full mesh and its distant card use the same site tint.

**Walking through leaves** uses [FloraRig.hlsli](../VoxelSpace64/FloraRig.hlsli) in both presets. To make a part move, record the start of its vertices in [floraModels.h](../VoxelSpace64/floraModels.h) and call `RigStrip` immediately after its connected quads. The base pivots at the midpoint of the first edge. A longer strip gets a second joint along a shared edge. For a stalk with attached geometry, use `Bind` with an explicit root, tip and optional fold, as in `Monstera()`. The fold must start with the two vertices on the hinge. Keep rigid fruit and wood outside the bound range.

Tune contact angle with `flex` and wind amplitude with `wind` in radians. `BendLeaf` reads the current player capsule and up to ten previous positions. The 0.07 s interval matches the trail recorded by `cameraController.cpp`. The poses are visual only. Stem collision and the cached shadow stay independent of temporary contact.

**F9** compares adaptive foliage with full meshes. The distant column renderer takes over from roughly 1,400 to 1,750 m. V2 stores the first 16 m of canopy height at the original precision, then compresses heights up to 80 m. Change the encoder in [TerrainGenerateColorCS.hlsl](../VoxelSpace64/TerrainGenerateColorCS.hlsl) and decoder in [TerrainColumnSampling.hlsli](../VoxelSpace64/TerrainColumnSampling.hlsli) together. The workbook in [sandbox/assets](assets/Archipelago%20Biome-flora%20Plan.xlsx) links habitat IDs, plant status, placement and forest types.

## Checks for seed 12345

On an 8 m survey grid, the starting island's two farthest sampled shores are about 19.26 km apart. The highest sample is about 2,511 m above sea level. About 59% of dry samples have a grade below 5%, including roughly 23 km² between 120 and 400 m elevation. This measures ground slope alone. Trees and other obstacles can still block a route.

[terrain_feedback_check.cpp](../tools/terrain_feedback_check.cpp) tests Classic and V2 in one GPU pipeline. It compares the visual and walking surfaces on chunk (−1, 3) and checks water levels at shared LOD coordinates. Three additional surveys flood from the ocean through orthogonally adjacent samples with at least 2 m depth and at most 0.85 m of water-level change per 8 m. The test must reach seven lakes and the lower plunge pool. If you change the seed, size or drainage layout, recheck the fixtures and bookmarks together. F1 saves for this layout use a separate filename so old coordinates do not put you in open water.
