# Base-map feedback and walking

`TerrainGenerator::getBaseMapCache()` exposes reusable, CPU-readable bare-ground
maps. It is independent of the camera controller. Gameplay, physics and other
systems can request the same maps and hold immutable snapshots.

Each terrain-local 1024m chunk owns a 1024x1024 float heightmap sampled every
meter. One extra east column and south row hold actual neighboring samples for
interpolation at chunk edges: storage is 1025x1025, approximately 4.01 MiB.
`getRow(z)` exposes the 1024 owned samples, and `sample(x,z)` interpolates heights
and gradients within the map. Heights are meters relative to the terrain object.
These are base heights: neither the depth generator's microdetail noise nor the
material/grass height stamps are included. Lake beds remain ground; the optional
flat water display does not replace them with a walkable water surface.

```cpp
auto& maps = generator->getBaseMapCache();
maps.requestChunk({-49, 14}); // Terrain-local chunk address, not a scene address.
if (auto map = maps.getMap({-49, 14})) {
    const float height = map->sample(100.25, 500.75).height;
    const auto row = map->getRow(0);
}

// This query automatically queues a missing map. No result means not ready.
auto sample = maps.sample(-50075.75, 14836.75); // Terrain-local meter coordinates.

// Scene-world convenience query includes chunk translation, yaw and scale.
auto ground = terrain.sampleGround(camera.transform.GetWorldPosition());
if (ground) {
    // ground->position is a WorldPosition; ground->normal is world-space.
}
```

The cache API runs on the main thread. A returned `shared_ptr<const BaseHeightMap>`
is an immutable snapshot that can be read on a worker without touching the cache.
Callers retaining old snapshots own that additional memory. Cache bookkeeping,
requests and freshness checks still belong on the main thread.

## Scheduling and memory

Renderer prefetches a 3x3 neighborhood around the camera in each active generated
terrain's local coordinates, even in fly mode. Explicit requests have priority
over prefetch, so other systems can request maps outside that neighborhood.
They are serviced while the generator belongs to an active rendered terrain.
`setMaxMaps(1..64)` changes the per-generator LRU limit; the default nine maps
hold approximately **36.1 MiB** of CPU samples. Small limits prefetch only the
nearest chunks. `getStatistics()` reports maps, fresh/pending counts and bytes.

Only one map is built at a time, in 64-row GPU strips per rendered frame. A map
takes 17 submitted strips; nine maps can take at least 153 rendered frames to
warm. This is a work budget, not a fixed time guarantee. Complete rows are copied
through ezD3D12's generic `ReadbackBuffer`. The CPU publishes a map only after
its frame fence completes. Polling and sampling never wait for that fence.
Feedback uses reusable GPU working buffers and a small readback pool. A fresh,
stationary neighborhood schedules no further feedback generation or transfers.
Visual terrain residency, mip selection and rendering remain separate.

## Revisions and future edits

`getBaseMapRevision()` changes with seed/depth settings. Color and material detail
changes leave base maps valid. A source change invalidates the cache immediately,
including for consumers already holding a cache reference.

`invalidateChunk(chunk)` invalidates that chunk and existing adjacent cached maps
conservatively, covering shared interpolation borders. `invalidateAll()` invalidates
all entries. Old snapshots remain immutable, but `isCurrent(*map)` becomes false.
Normal `getMap`/`sample` queries reject stale data; `getMap(chunk, true)` explicitly
permits a stale snapshot. `getRevision()` identifies the source revision and
`getVersion()` identifies the individual request/publication generation.

Request tokens reject late GPU results after invalidation, eviction, settings
changes or cancellation. A producer can use `acquire()` and publish a correctly
tagged `BaseHeightMap` through `complete()`, or `cancel()`/`fail()` the request.
This also supports later edited-map providers. Invalidation alone does not deform
the terrain; the actual generation/edit source must be updated too.

## Walking

Main binds `cameraControls.SetWalkingTerrain(&terrain)` once. **F5** toggles
`CameraTravelMode::Fly/Walk`. **Tab** still toggles WorldUp/CameraUp movement;
fly mode keeps the previous behavior, while walking projects movement onto the
horizontal plane. Space/Shift remain vertical movement controls in fly mode.

The sandbox sets a 1.72 m standing eye height and walks at 1.65 m/s.
Hold Control to run, hold Shift to crouch and press Space to jump.
In flight, Space and Shift still control altitude. Walking uses yaw alone.
The engine defaults are configurable on the controller.

```cpp
cameraControls.walkSpeed = 1.4f;
cameraControls.eyeHeight = 2.0f;
cameraControls.crouchHeight = 1.1f;
cameraControls.jumpHeight = .48f;
cameraControls.bobAmplitude = .009f;
cameraControls.limitWalkSlope = true;
cameraControls.maxWalkSlopeDegrees = 45.0f;
```

The controller advances the feet in steps up to 1/120 s and caps stalled
frames at 0.25 s. Missing terrain feedback holds the last valid position.
Grounded travel advances the gait phase. Eye suspension, landing compression
and sway affect the view independently of the body. Walking off a drop
greater than 35 cm starts a fall. Water still uses the underlying bed.

During walking, scatter collects up to 512 plant sites within 12 m,
including sites behind the camera. An asynchronous readback supplies
rotated, scaled trunk and branch segments for the next movement updates.
The cache refreshes after 2 m of horizontal travel. Initial entry and
teleports can briefly precede the first local collision data. Stem radii
approximate the taper by averaging each segment's endpoints. Shrubs slow
travel while the vertex shader bends foliage around the body and ten recent
foot positions. Contact fades over 0.7 s and leaves the cached shadows alone.

Generated terrain uses the feedback cache. Loaded terrain queries its existing
CPU base image directly, without detail atlas heights. Both paths support upright
terrain with chunk translation, yaw and nonzero horizontal scale. Pitch/roll would
require a vertical-ray/heightfield intersection and currently returns no sample.
At 1m spacing, feedback intentionally approximates submeter visual landforms.
The generator's existing coordinate/noise limits still apply; unsupported feedback
requests report `State::Unavailable` and cannot poison the cache when moving back
to a supported area.

## Validation

`tools/terrain_feedback_check.cpp` exercises CPU interpolation, neighbor borders,
negative chunks, LRU limits, explicit consumer priority, stale snapshots, request
versions, abandoned readback resource lifetime, in-flight overwrite protection,
GPU strips versus bare base generation, nine-map automatic residency, source
changes during generation, no stationary feedback work, and walking behavior.
It requires the D3D12 debug layer and rejects GPU error/corruption messages.
The diagnostic's `--timing` option records per-strip GPU samples. Saved results
and their limits are in `../outputs/terrain_validation/base_feedback_results/RESULTS.md`.
