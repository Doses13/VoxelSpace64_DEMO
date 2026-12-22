#include "pch.h"

#include "renderer.h"
#include "scene.h"
#include "voxelTerrain.h"

#include <cstddef>
#include <exception>
#include <stdexcept>
#include <algorithm>
#include <cstring>
#include <limits>
#include <iterator>
#include <cmath>

VS64::Renderer::~Renderer()
{
    // Wait before renderer-owned buffers and pipelines are destroyed.
    graphicsContext.Shutdown();
    ResetTerrainFeedback();
}

bool VS64::Renderer::Initialize(HWND hwnd)
{
    ready = false;
    graphicsContext.Shutdown();
    ResetTerrainFeedback();
    meshResources.clear();
    terrainResources.clear();
    generatedResources.clear();
    generationPipeline.reset();
    flora.reset();
    v2Flora.reset();
    atmosphere.reset();
    weatherSource=nullptr;
    generatedZero.reset(); generatedColor.reset(); generatedSelection.reset(); generatedBounds.reset();
    terrainDraws.clear();
    terrainPipeline.reset();
    terrainRootSignature.reset();
    columnCooperativePipeline.reset(); columnResolvePipeline.reset();
    columnRootSignature.reset(); columnResolveRootSignature.reset();
    for (auto& frame : frames)
    {
        frame.instanceBuffer.reset();
        frame.terrainConstants.reset();
        frame.generatedConstants.reset();
        frame.floraConstants.reset();
        frame.atmosphereConstants.reset();
        frame.columns.clear();
        frame.meshes.clear();
    }
    for (auto& pipeline : meshPipelines)
        pipeline.reset();
    meshRootSignature.reset();
    graphicsContext.SetDepthClearValue(0.0f);
    if (!graphicsContext.Initialize(hwnd))
        return false;

    try
    {
        ezD3D12::PipelineDesc meshDesc;
        meshDesc.reverseDepth = true;
        meshDesc.vertexShader = L"TriangleVS.cso";
        meshDesc.pixelShader = L"TrianglePS.cso";
        meshDesc.vertexLayout = {
            { "POSITION", offsetof(Vertex, position), ezD3D12::VertexFormat::Float3 },
            { "COLOR", offsetof(Vertex, color), ezD3D12::VertexFormat::Float3 }
        };
        for (unsigned int row = 0; row < 4; ++row)
        {
            meshDesc.vertexLayout.push_back({
                "INSTANCE_MATRIX", row * 16, ezD3D12::VertexFormat::Float4,
                row, 1, true
            });
        }

        meshRootSignature =
            std::make_unique<ezD3D12::RootSignature>(
                graphicsContext,
                std::initializer_list<ezD3D12::ConstantBufferBinding>{}
            );

        for (size_t index = 0; index < meshPipelines.size(); ++index)
        {
            const auto mode = static_cast<MeshRenderMode>(index);
            meshDesc.topology = mode == MeshRenderMode::Lines
                ? ezD3D12::PipelineDesc::Topology::Lines : ezD3D12::PipelineDesc::Topology::Triangles;
            meshDesc.fill = mode == MeshRenderMode::Wireframe
                ? ezD3D12::PipelineDesc::Fill::Wireframe : ezD3D12::PipelineDesc::Fill::Solid;
            meshPipelines[index] = std::make_unique<ezD3D12::Pipeline>(
                graphicsContext, *meshRootSignature, meshDesc);
        }

        ready = true;
        return true;
    }
    catch (const std::exception& error)
    {
        OutputDebugStringA(error.what());
        for (auto& pipeline : meshPipelines)
            pipeline.reset();
        meshRootSignature.reset();
        terrainPipeline.reset();
        terrainRootSignature.reset();
        graphicsContext.Shutdown();
        return false;
    }
}

void VS64::Renderer::InitializeSplats()
{
    terrainRootSignature = std::make_unique<ezD3D12::RootSignature>(graphicsContext,
        std::initializer_list<ezD3D12::ConstantBufferBinding>{ { 0, ezD3D12::ShaderStage::Vertex } },
        std::initializer_list<ezD3D12::TextureBinding>{
            { 0, ezD3D12::ShaderStage::Vertex }, { 1, ezD3D12::ShaderStage::Vertex },
            { 2, ezD3D12::ShaderStage::Vertex }, { 3, ezD3D12::ShaderStage::Vertex },
            { 4, ezD3D12::ShaderStage::Vertex }, { 5, ezD3D12::ShaderStage::Vertex },
            { 6, ezD3D12::ShaderStage::Vertex }, { 7, ezD3D12::ShaderStage::Vertex },
            { 8, ezD3D12::ShaderStage::Vertex }, { 9, ezD3D12::ShaderStage::Vertex }
        },
        std::initializer_list<ezD3D12::SamplerBinding>{
            { 0, ezD3D12::ShaderStage::Vertex, ezD3D12::SamplerFilter::Linear },
            { 1, ezD3D12::ShaderStage::Vertex, ezD3D12::SamplerFilter::Point },
            { 2, ezD3D12::ShaderStage::Vertex, ezD3D12::SamplerFilter::Linear, ezD3D12::SamplerAddress::Wrap },
            { 3, ezD3D12::ShaderStage::Vertex, ezD3D12::SamplerFilter::Point, ezD3D12::SamplerAddress::Wrap }
        });
    ezD3D12::PipelineDesc terrainDesc;
    terrainDesc.reverseDepth = true;
    terrainDesc.vertexShader = L"TerrainSplatVS.cso";
    terrainDesc.pixelShader = L"TerrainSplatPS.cso";
    terrainDesc.topology = ezD3D12::PipelineDesc::Topology::TriangleStrip;
    // Empty vertex layout: corners come from the vertex ID.
    terrainPipeline = std::make_unique<ezD3D12::Pipeline>(
        graphicsContext, *terrainRootSignature, terrainDesc);
}

void VS64::Renderer::Render(Scene& scene, Camera& camera)
{
    if (!ready)
        throw std::runtime_error("Renderer is not ready.");
    // A failed frame must not be followed by writes into potentially in-use buffers.
    ready = false;
    graphicsContext.ResizeToClient();
    const float aspectRatio =
        static_cast<float>(graphicsContext.GetWidth()) /
        static_cast<float>(graphicsContext.GetHeight());

    PollTerrainFeedback();
    camera.transform.NormalizePosition();
    for(auto& object:scene.GetObjects()) object->transform.NormalizePosition();
    renderOrigin=camera.transform.GetWorldPosition();
    DirectX::XMStoreFloat4x4(
        &viewProjection,
        camera.GetViewMatrix(renderOrigin) *
        camera.GetProjectionMatrix(aspectRatio)
    );

    if (!graphicsContext.BeginFrame({ 0.53f, 0.81f, 0.92f, 1.0f }))
        throw std::runtime_error("Failed to begin frame.");

    // BeginFrame waited only for this slot. Other slots can still be on the GPU.
    auto& frame = frames[graphicsContext.GetFrameIndex()];
    frame.meshes.clear();
    auto& instanceBuffer = frame.instanceBuffer;

    for (auto& resources : meshResources)
        resources.instances.clear();
    terrainDraws.clear();

    for (const auto& object : scene.GetObjects())
    {
        if (object->active)
            object->Render(*this);
    }

    // Explicit pass order: terrain first, meshes afterward, sharing the depth
    // buffer cleared by BeginFrame. Scene insertion order does not control this.
    weatherSource=nullptr;
    displaySource=nullptr;
    for (const auto* terrain:terrainDraws)
    {
        if (!terrain->m_generator) continue;
        if (terrain->m_atmosphere) { weatherSource=displaySource=terrain; break; }
        if (!displaySource) displaySource=terrain;
    }
    if(weatherSource)
    {
        // Quantize only the two cached shadow maps to 0.05 degree intervals.
        // The sun disc and sky colors use the continuous solar clock.
        lightingKey=int(std::round(weatherSource->m_hours*300))%7200;
        auto light=VoxelTerrain::sunDirectionAt(lightingKey/300.f);
        if(light.y<-.21f) light={-light.x,-light.y,-light.z};
        light.y=std::max(.025f,light.y);
        DirectX::XMStoreFloat3(&lightDirection,DirectX::XMVector3Normalize(DirectX::XMLoadFloat3(&light)));
    }
    PrepareTerrainFeedback(camera);
    PrepareGeneratedTerrain(camera);
    frame.terrainDrawCount=0;
    std::erase_if(terrainResources,[](const TerrainResources& r){return r.source.expired();});
    if (std::any_of(terrainDraws.begin(),terrainDraws.end(),[](const VoxelTerrain* t) {
        return t->m_renderMode==TerrainRenderMode::Splats;
    }))
    {
        if (!terrainPipeline) InitializeSplats();
        RenderTerrainPass(frame, camera);
        RenderGeneratedTerrain(frame, camera);
    }
    RenderTerrainColumns(frame, camera);
    RenderFlora(frame, camera);

    // Drop meshes no longer owned by a scene or game asset.
    std::erase_if(meshResources, [](const MeshResources& resources) {
        return resources.source.expired();
    });

    size_t instanceCount = 0;
    const size_t maxInstances =
        std::numeric_limits<unsigned int>::max() / sizeof(DirectX::XMFLOAT4X4);
    for (const auto& resources : meshResources)
    {
        if (resources.instances.size() > maxInstances - instanceCount)
            throw std::overflow_error("Too many mesh instances.");
        instanceCount += resources.instances.size();
    }

    const size_t instanceBytes = instanceCount * sizeof(DirectX::XMFLOAT4X4);
    if (instanceBytes && (!instanceBuffer || instanceBuffer->GetCapacity() < instanceBytes))
    {
        // Leave room for growth instead of allocating on every added object.
        const size_t oldCapacity = instanceBuffer ? instanceBuffer->GetCapacity() : 0;
        instanceBuffer = std::make_unique<ezD3D12::Buffer>(
            graphicsContext, std::max(instanceBytes, oldCapacity * 2));
    }

    size_t offset = 0;
    for (const auto& resources : meshResources)
    {
        const size_t bytes = resources.instances.size() * sizeof(DirectX::XMFLOAT4X4);
        if (bytes)
        {
            instanceBuffer->SetData(resources.instances.data(), bytes, offset);
            offset += bytes;
        }
    }

    const ezD3D12::Pipeline* boundPipeline = nullptr;
    offset = 0;
    for (const auto& resources : meshResources)
    {
        if (resources.instances.empty())
            continue;

        const size_t count = resources.instances.size();
        const size_t vertexCount = resources.uploadedVertices.size() / sizeof(Vertex);
        const auto* pipeline = meshPipelines[static_cast<size_t>(resources.mode)].get();
        if (pipeline != boundPipeline)
        {
            pipeline->Bind(graphicsContext);
            boundPipeline = pipeline;
        }
        frame.meshes.push_back(resources.vertices);
        graphicsContext.BindVertexBuffer(*resources.vertices, sizeof(Vertex), vertexCount);
        graphicsContext.BindVertexBuffer(
            *instanceBuffer, sizeof(DirectX::XMFLOAT4X4), count, 1, offset);
        graphicsContext.Draw(
            static_cast<unsigned int>(vertexCount), static_cast<unsigned int>(count));
        offset += count * sizeof(DirectX::XMFLOAT4X4);
    }

    if (displaySource) RenderAtmosphere(frame,camera);
    if (!graphicsContext.EndFrame())
        throw std::runtime_error("Failed to end frame.");
    ready = true;
}

void VS64::Renderer::DrawMesh(const MeshObject& object)
{
    if (!object.mesh || object.mesh->vertices.empty())
        return;

    const auto& vertices = object.mesh->vertices;
    const size_t vertexCount = vertices.size();
    const auto mode = object.mesh->renderMode;
    if (static_cast<size_t>(mode) >= meshPipelines.size())
        throw std::invalid_argument("Unknown mesh render mode.");
    const size_t verticesPerPrimitive = mode == MeshRenderMode::Lines ? 2 : 3;
    if (vertexCount % verticesPerPrimitive != 0)
        throw std::invalid_argument("Mesh vertex count must be a multiple of two for lines or three for triangles.");

    // Keep the size representable by ezD3D12's vertex-buffer view.
    if (vertexCount >
        std::numeric_limits<unsigned int>::max() / sizeof(Vertex))
    {
        throw std::overflow_error("Mesh is too large.");
    }

    const size_t vertexBytes = vertexCount * sizeof(Vertex);

    // Identity is the shared Mesh asset, not an expensive geometry comparison
    // across unrelated assets. Compare its own bytes to detect public-vector edits.
    auto found = std::find_if(meshResources.begin(), meshResources.end(),
        [&](const MeshResources& resources) {
            return resources.source.lock() == object.mesh;
        });
    if (found == meshResources.end())
    {
        meshResources.emplace_back();
        found = std::prev(meshResources.end());
        found->source = object.mesh;
    }
    auto& resources = *found;
    resources.mode = mode;
    // Check geometry once per mesh per frame, not once per instance.
    if (resources.instances.empty() &&
        (resources.uploadedVertices.size() != vertexBytes ||
         std::memcmp(resources.uploadedVertices.data(), vertices.data(), vertexBytes) != 0))
    {
        // Replace changed geometry instead of overwriting memory another frame
        // may be reading. Submitted frames retain their old buffer versions.
        auto replacement = std::make_shared<ezD3D12::Buffer>(graphicsContext, vertexBytes);
        replacement->SetData(vertices.data(), vertexBytes);
        resources.vertices = std::move(replacement);
        resources.uploadedVertices.resize(vertexBytes);
        std::memcpy(resources.uploadedVertices.data(), vertices.data(), vertexBytes);
    }

    DirectX::XMFLOAT4X4 worldViewProjection;

    DirectX::XMStoreFloat4x4(
        &worldViewProjection,
        object.transform.GetMatrix(renderOrigin) *
        DirectX::XMLoadFloat4x4(&viewProjection)
    );

    resources.instances.push_back(worldViewProjection);
}

VS64::Renderer::TerrainSpace VS64::Renderer::GetTerrainSpace(const VoxelTerrain& terrain,const Camera& camera) const
{
    using namespace DirectX;
    TerrainSpace result;
    XMStoreFloat4x4(&result.world,XMMatrixScaling(terrain.transform.scale.x,terrain.transform.scale.y,terrain.transform.scale.z)*
        XMMatrixRotationRollPitchYaw(terrain.transform.rotation.x,terrain.transform.rotation.y,terrain.transform.rotation.z));
    const auto& m=result.world;
    const double a=m._11,b=m._12,c=m._13,d=m._21,e=m._22,f=m._23,g=m._31,h=m._32,i=m._33;
    const double determinant=a*(e*i-f*h)-b*(d*i-f*g)+c*(d*h-e*g);
    if(!std::isfinite(determinant) || determinant==0) return result; // Existing callers skip singular transforms.
    auto local=[&](Double3 p) -> Double3 {
        return {(p.x*(e*i-f*h)+p.y*(f*g-d*i)+p.z*(d*h-e*g))/determinant,
            (p.x*(c*h-b*i)+p.y*(a*i-c*g)+p.z*(b*g-a*h))/determinant,
            (p.x*(b*f-c*e)+p.y*(c*d-a*f)+p.z*(a*e-b*d))/determinant};
    };
    const auto terrainPosition=terrain.transform.GetWorldPosition();
    const auto cameraPosition=camera.transform.GetWorldPosition();
    const auto cameraLocal=local(cameraPosition.Difference(terrainPosition));
    // Keep both the matrix and terrain geometry close to the camera, not just
    // the matrix: adding a giant sample coordinate would undo origin rebasing.
    if(terrain.m_generator || terrain.m_tiling)
    {
        result.offsetX=std::floor(cameraLocal.x/ChunkSize)*ChunkSize;
        result.offsetZ=std::floor(cameraLocal.z/ChunkSize)*ChunkSize;
    }
    const auto lodPosition=terrain.m_hasLODOrigin ? WorldPosition{terrain.m_lodOriginChunk,terrain.m_lodOrigin} : cameraPosition;
    const auto lodLocal=local(lodPosition.Difference(terrainPosition));
    result.absoluteOriginX=lodLocal.x; result.absoluteOriginZ=lodLocal.z;
    result.localCamera={float(cameraLocal.x-result.offsetX),float(cameraLocal.y),float(cameraLocal.z-result.offsetZ)};
    result.localOrigin={float(lodLocal.x-result.offsetX),float(lodLocal.y),float(lodLocal.z-result.offsetZ)};
    result.origin=lodPosition.RelativeTo(renderOrigin);
    const auto translation=terrainPosition.Difference(renderOrigin);
    result.world._41=float(translation.x+result.offsetX*a+result.offsetZ*g);
    result.world._42=float(translation.y+result.offsetX*b+result.offsetZ*h);
    result.world._43=float(translation.z+result.offsetX*c+result.offsetZ*i);
    return result;
}

void VS64::Renderer::DrawTerrain(const VoxelTerrain& object)
{
    if (object.m_generator) { terrainDraws.push_back(&object); return; }
    const size_t count = size_t(object.m_width) * object.m_height;
    if (!count || object.m_heightmap.size() != count || object.m_colormap.size() != count)
        return; // A terrain can be created before its maps have been loaded.
    if (count > std::numeric_limits<unsigned int>::max())
        throw std::overflow_error("Too many terrain samples for one draw.");
    terrainDraws.push_back(&object);
}



