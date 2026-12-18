# 2D shader textures

`Texture2D` owns a single-mip texture in default GPU memory and its CPU-side SRV descriptor. It takes raw pixels, not filenames. Supported formats are `R8_UNorm`, `R8_UInt`, `R16_UNorm`, `R32_Float`, and `RGBA8_UNorm`. UNorm reads normalize the stored integers; R8_UInt reads as an integer. R32_Float stores the float values supplied by the caller. No scaling, gamma conversion, or image decoding is applied.

Create textures after `GraphicsContext::Initialize`. Existing constant-buffer-only root-signature calls remain valid. Add texture bindings as the optional third constructor argument:

```cpp
ezD3D12::RootSignature root(
    graphics,
    { { 0, ezD3D12::ShaderStage::Vertex } },  // b0: root parameter 0
    {
        { 0, ezD3D12::ShaderStage::Vertex }, // t0: root parameter 1
        { 1, ezD3D12::ShaderStage::Vertex }  // t1: root parameter 2
    });

ezD3D12::Texture2D height(graphics, width, heightPixels,
    ezD3D12::TextureFormat::R32_Float);
ezD3D12::Texture2D color(graphics, width, heightPixels,
    ezD3D12::TextureFormat::RGBA8_UNorm);

// During a frame, only on first upload or when the data changes:
graphics.UploadTexture(height, heightMeters.data(),
    heightMeters.size() * sizeof(float));
graphics.UploadTexture(color, rgbaPixels.data(),
    rgbaPixels.size() * sizeof(uint32_t));

// During every draw that uses this pipeline:
pipeline.Bind(graphics);
graphics.BindConstantBuffer(0, constants);
graphics.BindTexture(1, height);
graphics.BindTexture(2, color);
graphics.Draw(6, width * heightPixels);
```

This is a binding example, not a complete terrain renderer. Create a pipeline with matching shaders and an empty vertex layout to generate corners using SV_VertexID / SV_InstanceID. Texture2D.Load in the vertex or pixel shader needs no sampler. For example `Texture2D<float> heightMap : register(t0);` can read an R32_Float texture with `heightMap.Load(int3(x, y, 0))`. Match root-signature visibility to the stages actually reading each texture.

`UploadTexture(texture, pixels, byteCount, sourceRowPitch = 0)` must be called between a successful BeginFrame and EndFrame. A zero source pitch means tightly packed rows. The function validates source bounds, pads rows using GetCopyableFootprints, copies source pixels immediately to upload memory, records the GPU copy, and transitions to vertex/pixel shader reading. CPU source memory can be released as soon as the function returns. It does not stall the CPU waiting for the GPU. Updates on the same owning graphics context are ordered with earlier draws, including draws in submitted frames. Cross-context use and resources from an earlier initialization are rejected.

Each frame has a shader-visible SRV heap. BindTexture copies a fresh descriptor into it and retains the texture resource until that frame's fence completes. Upload buffers receive the same retention. A Texture2D wrapper may be destroyed after recording its upload/draw without releasing resources the GPU still needs. Descriptor slots are recycled only after their frame completes. The initial capacity is 4096 BindTexture calls per frame, exposed as TextureBindingsPerFrame; exceeding it throws instead of overwriting active descriptors. Bind texture tables again after binding a different root signature.

RootSignature also accepts an optional fourth list of SamplerBinding entries. These create static samplers (s-registers) without consuming a root parameter or a frame descriptor. SamplerFilter supports Point and Linear (bilinear within a mip, nearest mip); SamplerAddress supports Clamp and Wrap. For example `{ { 0, ShaderStage::Vertex, SamplerFilter::Linear, SamplerAddress::Clamp } }` pairs with `SamplerState linearClamp : register(s0)` and `texture.SampleLevel(linearClamp, uv, 0)` in a vertex shader. Match sampler stage visibility to its shader usage.

These texture APIs are for single-mip, shader-readable textures. Compute dispatch and GPU storage buffers are described below; writable textures, texture arrays, and automatic mip generation remain separate future additions. A zero-sized texture, unsupported format, binding before upload, or upload/binding outside a frame is rejected.

Verification: Debug and Release solution builds; hidden-window D3D12 smoke test with exact GPU readback, 3x2 textures, padded source rows, vertex/pixel shader texture reads, a procedural triangle with empty input layout, early texture destruction, queued updates across reused frame slots, and invalid-input checks. The Debug test checks for D3D12 error/corruption messages.

## GPU storage and compute

`CopyBufferToTexture(texture, storage, rowPitch)` records a whole-texture GPU
copy from byte offset zero of a GPUBuffer. `rowPitch` must cover a row and be
256-byte aligned; the source bytes must already match the destination format.
It transitions storage to COPY_SOURCE, orders any previous UAV writes, copies
the pixels, and leaves the texture ready for shader sampling. An existing
texture can be replaced this way too. Both allocations are pinned to the frame.
No CPU pixel transfer or wait occurs. Constant-buffer bindings also retain
their allocations until the frame completes; callers must still avoid modifying
upload bytes while that frame uses them.

GPUBuffer is DEFAULT-heap storage for StructuredBuffer/RWStructuredBuffer or raw shader access. Buffer remains the CPU-writable upload/constant/vertex buffer. RootSignature accepts an optional fifth initializer list of StorageBufferBinding entries; these root SRVs/UAVs follow constant-buffer roots and texture descriptor tables. ShaderStage::All is used for compute bindings.

ComputePipeline loads compiled compute bytecode and binds a compute root signature. BindConstantBuffer, BindTexture, and BindStorageBuffer target the last bound graphics/compute pipeline. Dispatch records work on the existing direct queue. BindStorageBuffer automatically transitions storage between UAV writes and shader reads and pins it to the frame, so cached storage can be evicted without releasing memory still in use by the GPU. Rebinding writable storage already in UAV state inserts a UAV ordering barrier before its next dispatch, allowing safe buffer recycling and dependent writes on this queue.

Texture2D remains generic single-mip storage. VS64 currently packs each detail mip into a separate padded atlas; ezD3D12 has no knowledge of tiles, terrain, LOD bands, or image files.

`UploadBuffer(storage, data, byteCount, offset=0)` records a CPU-to-DEFAULT
storage copy during an active frame. Source bytes are copied into retained
upload memory immediately, so the caller can release them on return. The
function checks ownership and bounds and transitions the destination to
COPY_DEST. BindStorageBuffer subsequently transitions it for the next shader
use. Copies and draws remain ordered on the owning direct queue without a CPU
wait. The wrapper can be destroyed after recording because the frame pins both
the upload resource and destination until completion.

## Tables of separate textures

`TextureBinding::count` defaults to one. Set it to N for an HLSL declaration
such as `Texture2D<float> levels[N] : register(t0)`. Bind an equally sized span
of uploaded `Texture2D` pointers with `BindTextures(rootParameterIndex, levels)`.
The function copies contiguous SRVs into the frame heap and pins every resource.
It consumes N descriptors, but only one root parameter. Each texture can have
different dimensions. This is a descriptor array of separate Texture2D objects,
not a Texture2DArray resource. Use NonUniformResourceIndex for an index that
can vary across shader lanes. Existing one-texture bindings keep their behavior.

## Optional GPU timing

Call `EnableGPUTiming(true)` before Initialize to allocate two timestamp queries
per frame slot and a small readback buffer. It is disabled by default.
`GetLastGPUTimeMilliseconds()` returns an optional duration for the latest
completed frame slot and never waits. It returns empty before a sample completes
or when timing is disabled. Queries surround recorded work after frame clears
and before Present; they do not measure total application frame time or FPS
percentiles. Slot fences prevent reads of GPU work that is still running.


## GPU-written draw arguments

GraphicsContext::DrawIndirect(GPUBuffer&, byteOffset=0) executes one non-indexed instanced draw from four uint32 values: vertex count per instance, instance count, first vertex, and first instance. The byte offset must be four-byte aligned and leave room for the complete 16-byte record. A graphics pipeline must be bound, and the argument buffer must belong to this context.

The context creates the generic draw command signature during initialization. DrawIndirect transitions the argument buffer from compute access to INDIRECT_ARGUMENT and pins it to the frame. BindStorageBuffer can transition it back for a later compute phase. The GPU may write zero instances; the CPU never needs to read the counter. This remains a generic capability; VS64's current direct terrain path does not use it. ezD3D12 has no terrain or LOD knowledge.


## Four-vertex rectangles

PipelineDesc::Topology::TriangleStrip binds a triangle-strip primitive topology. A generated rectangle can use Draw(4, instanceCount), with corners supplied by SV_VertexID and centers supplied by SV_InstanceID. Ordinary Triangles and Lines retain their existing behavior.

## Depth convention

PipelineDesc::reverseDepth defaults to false (LESS depth comparison). Setting it to true selects GREATER. Before initializing the graphics context, call SetDepthClearValue(0.0f) for reversed projection/depth, or keep its default 1.0f for conventional depth. The value is used for both optimized depth-buffer creation and frame clears. It must be finite and between zero and one; changing it after initialization is rejected. The caller supplies the matching projection. VS64 uses reverse-Z for its camera, terrain, and meshes; ezD3D12 itself has no camera or terrain knowledge.
