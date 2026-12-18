# Chunk positions

Every `SceneObject`, including cameras and terrain, uses `transform.chunk.x/z`
(signed 64-bit integers) and `transform.position` (local float meters). A chunk
is 1024m by 1024m. Local X/Z are canonical in `[0,1024)`; Y is still a float
altitude. Crossing left of zero enters chunk -1, rather than truncating to 0.

```cpp
auto chunk = camera0.getCurrentChunk(); // chunk.x, chunk.z
auto position = camera0.transform.GetWorldPosition(); // .chunk and .local
object.transform.SetWorldPosition(25000.0, 30.0, -4000.0); // Absolute teleport.
object.transform.SetWorldPosition({{1000000000000000LL, -7}, {10, 30, 20}});
```

CameraController and Renderer normalize chunk crossings automatically. Existing
movement and rotation code in main does not need chunk arithmetic. Direct writes
to `transform.position` edit the **local** position in the current chunk; use
`SetWorldPosition` for an absolute teleport after the object has moved. The chunk
query also works before normalization if local coordinates are temporarily out
of range. Store full WorldPosition values instead of reconstructing a giant
float world position.

The renderer subtracts the camera's chunk address before converting differences
to floats. Mesh instance matrices and terrain/mesh depth use this shared camera
frame. It also rebases tiled/generated terrain geometry within terrain space;
otherwise a giant terrain sample coordinate would undo matrix rebasing. Loaded
map texture offsets reduce to their map periods. Generated texture origins are
converted to the same nearby geometry frame while cache addresses remain fixed.
This applies to splats and cooperative columns, including transformed terrain.

`setLODOrigin(float3)` still accepts absolute meter coordinates near the origin.
For a distant explicit origin, use `setLODWorldOrigin(worldPosition)`.

F1 spawn saves now contain a version header, exact chunk integers, local position
and rotation. Previous six-float spawn files still load. Debug and Release still
use their own spawn.txt beside their executable.

This establishes large-address scene positioning and nearby rendering, not an
unlimited procedural coordinate domain. The current generator retains its signed
32-bit sample lattice and float noise math relative to the terrain object's
origin. At default density its lattice reaches roughly +/-33,554km, and noise
precision degrades earlier far from that origin. Moving a whole terrain object
and its scene to a distant chunk preserves its local generated landscape, but
walking arbitrarily far over one fixed procedural terrain still requires a
separate generator-coordinate extension. Mesh vertices and vertical altitudes
also remain floats; large mesh assets should be split into local pieces.

Validation: camera movement covers all directions, negative boundaries, tiny
steps and very large integer differences. Procedural rendering checks compare
images before/after a shared translation by 10^15 chunks in both axes, for loaded
and generated maps in both modes and for mesh depth ordering. These translations
must be pixel-identical; they do not claim new noise generation at those addresses.
