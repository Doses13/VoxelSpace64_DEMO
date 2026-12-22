#pragma once

#include <memory>
#include <ezD3D12/ezD3D12.h>
#include <DirectXMath.h>
#include <vector>
#include <array>
#include <cstdint>
#include "terrainGeneration.h"
#include "worldPosition.h"

namespace VS64
{
    class Scene;
    class Camera;
    class MeshObject;
    class VoxelTerrain;
    struct Mesh;
    enum class MeshRenderMode;

    class Renderer
    {
    public:
        ~Renderer();
        bool Initialize(HWND hwnd);
        void SetVSync(bool enabled) { graphicsContext.SetVSync(enabled); }
        void Render(Scene& scene, Camera& camera);
        void DrawMesh(const MeshObject& object);
        void DrawTerrain(const VoxelTerrain& object);
        // Publish finished transfers before game queries. Never waits for the GPU.
        void PollTerrainFeedback();

    private:
        ezD3D12::GraphicsContext graphicsContext;

        std::unique_ptr<ezD3D12::RootSignature> meshRootSignature;
        std::array<std::unique_ptr<ezD3D12::Pipeline>, 3> meshPipelines;
        std::unique_ptr<ezD3D12::RootSignature> terrainRootSignature;
        std::unique_ptr<ezD3D12::Pipeline> terrainPipeline;
        std::unique_ptr<ezD3D12::RootSignature> columnRootSignature, columnResolveRootSignature;
        std::unique_ptr<ezD3D12::ComputePipeline> columnCooperativePipeline;
        std::unique_ptr<ezD3D12::Pipeline> columnResolvePipeline;
        struct HeightBounds
        {
            struct Level
            {
                UINT width = 0, height = 0;
                std::vector<DirectX::XMFLOAT2> ranges;
            };
            std::vector<Level> levels;
            void Build(const std::vector<float>& heights, UINT width, UINT height);
            DirectX::XMFLOAT2 Query(double x0, double z0, double x1, double z1) const;
            DirectX::XMFLOAT2 QueryWrapped(double x0, double z0, double x1, double z1) const;
        };
        struct TerrainLevel
        {
            UINT width = 0, height = 0;
            std::unique_ptr<ezD3D12::Texture2D> heightTexture, colorTexture, lengthTexture;
            HeightBounds bounds;
        };
        struct DetailLevel
        {
            UINT tileSize = 1, columns = 1;
            std::unique_ptr<ezD3D12::Texture2D> height, color, length, edgeLength;
        };
        struct TerrainResources
        {
            std::weak_ptr<const unsigned char> source;
            std::vector<TerrainLevel> base;
            std::vector<DetailLevel> detail;
            std::unique_ptr<ezD3D12::GPUBuffer> columnBounds;
            std::unique_ptr<ezD3D12::Texture2D> selection, rawHeight, rawLength;
            uint64_t revision = 0;
            uint64_t detailRevision = 0;
            bool hasDetail = false;
            float minHeight = 0;
            float maxHeight = 0;
            float detailPeak = 0;
        };
        std::vector<TerrainResources> terrainResources;
        std::vector<const VoxelTerrain*> terrainDraws;
        struct GeneratedResources
        {
            std::weak_ptr<const unsigned char> source;
            std::weak_ptr<TerrainGenerator> generator;
            uint64_t revision = 0;
            std::vector<GeneratedTerrainTile> levels;
            float minHeight = 0, maxHeight = 0;
        };
        std::vector<GeneratedResources> generatedResources;
        std::unique_ptr<TerrainGenerationPipeline> generationPipeline;
        std::unique_ptr<ezD3D12::Texture2D> generatedZero, generatedColor, generatedSelection;
        std::unique_ptr<ezD3D12::GPUBuffer> generatedBounds;
        struct FrameResources;
        void PrepareGeneratedTerrain(const Camera& camera);
        void RenderGeneratedTerrain(FrameResources& frame, const Camera& camera);
        struct AtmosphereResources
        {
            std::unique_ptr<ezD3D12::RootSignature> cloudRoot, lightRoot, compositeRoot;
            std::unique_ptr<ezD3D12::ComputePipeline> cloud, light;
            std::unique_ptr<ezD3D12::Pipeline> composite;
            std::unique_ptr<ezD3D12::Texture2D> clouds, color, depth;
            std::unique_ptr<ezD3D12::GPUBuffer> density, litClouds;
            int lightingKey=-1;
            explicit AtmosphereResources(ezD3D12::GraphicsContext& graphics);
        };
        std::unique_ptr<AtmosphereResources> atmosphere;
        const VoxelTerrain* weatherSource = nullptr;
        const VoxelTerrain* displaySource = nullptr;
        int lightingKey=0;
        DirectX::XMFLOAT3 lightDirection{};
        void RenderAtmosphere(FrameResources& frame,const Camera& camera);
        struct FloraResources
        {
            std::unique_ptr<ezD3D12::RootSignature> scatterRoot, drawRoot;
            std::unique_ptr<ezD3D12::ComputePipeline> scatter;
            std::unique_ptr<ezD3D12::Pipeline> draw, shadowDraw;
            std::unique_ptr<ezD3D12::Texture2D> shadow;
            std::weak_ptr<TerrainGenerator> shadowSource;
            uint64_t shadowRevision=0, shadowUpdates=0;
            int lightingKey=-1;
            DirectX::XMFLOAT3 shadowCenter{};
            float shadowRadius=0, shadowLimit=0;
            DirectX::XMFLOAT4X4 shadowMatrix{};
            std::unique_ptr<ezD3D12::Texture2D> atlas, impostors;
            std::unique_ptr<ezD3D12::Buffer> vertices;
            std::unique_ptr<ezD3D12::GPUBuffer> instances, references, arguments, rigs;
            struct Contact { DirectX::XMFLOAT3 root; float scale; DirectX::XMFLOAT2 rotation; float tint,shade; UINT model; };
            struct Contacts { UINT count; Contact items[512]; };
            std::unique_ptr<ezD3D12::GPUBuffer> nearby;
            std::unique_ptr<ezD3D12::ReadbackBuffer> readback;
            std::weak_ptr<const unsigned char> contactSource;
            WorldPosition contactOrigin{};
            DirectX::XMMATRIX contactWorld{};
            uint64_t contactRevision=0;
            bool pending=false;
            struct Stem { DirectX::XMFLOAT3 a,b; float radius; };
            std::vector<std::vector<Stem>> stems;
            std::vector<D3D12_DRAW_ARGUMENTS> models;
            std::array<DirectX::XMUINT4,12> layers{};
            std::array<UINT,56> drawBases{};
            FloraResources(ezD3D12::GraphicsContext& graphics, bool v2);
        };
        std::unique_ptr<FloraResources> flora, v2Flora;
        void RenderFlora(FrameResources& frame, const Camera& camera);
        struct FeedbackJob
        {
            std::weak_ptr<TerrainGenerator> source;
            TerrainHeightCache::Request request;
            uint32_t nextRow=0;
            std::unique_ptr<ezD3D12::ReadbackBuffer> readback;
        };
        std::optional<FeedbackJob> feedbackBuild;
        std::vector<FeedbackJob> feedbackReads;
        std::vector<std::unique_ptr<ezD3D12::ReadbackBuffer>> feedbackReadbackPool;
        size_t feedbackNextSource=0;
        void PrepareTerrainFeedback(const Camera& camera);
        void ResetTerrainFeedback();

        struct MeshResources
        {
            std::weak_ptr<Mesh> source;
            std::shared_ptr<ezD3D12::Buffer> vertices;
            // Detect edits to the existing public Mesh::vertices without a new API.
            std::vector<unsigned char> uploadedVertices;
            std::vector<DirectX::XMFLOAT4X4> instances;
            MeshRenderMode mode{};
        };

        std::vector<MeshResources> meshResources;
        struct FrameResources
        {
            struct Columns
            {
                std::unique_ptr<ezD3D12::Buffer> constants;
                std::unique_ptr<ezD3D12::GPUBuffer> pixels, states;
                UINT width=0,height=0,segments=0;
            };
            std::vector<Columns> columns;
            std::unique_ptr<ezD3D12::Buffer> instanceBuffer;
            std::unique_ptr<ezD3D12::Buffer> terrainConstants;
            std::unique_ptr<ezD3D12::Buffer> generatedConstants;
            std::unique_ptr<ezD3D12::Buffer> floraConstants;
            std::unique_ptr<ezD3D12::Buffer> atmosphereConstants;
            UINT terrainDrawCount = 0;
            // Pin geometry versions until this frame's fence completes.
            std::vector<std::shared_ptr<ezD3D12::Buffer>> meshes;
        };
        std::array<FrameResources, ezD3D12::GraphicsContext::FramesInFlight> frames;
        void InitializeSplats();
        void RenderTerrainPass(FrameResources& frame, const Camera& camera);
        void RenderTerrainColumns(FrameResources& frame, const Camera& camera);
        void InitializeTerrainColumns();
        void UploadTerrain(TerrainResources& resources, const VoxelTerrain& terrain);
        DirectX::XMFLOAT4X4 viewProjection;
        WorldPosition renderOrigin;
        struct TerrainSpace
        {
            DirectX::XMFLOAT4X4 world;
            double offsetX=0,offsetZ=0,absoluteOriginX=0,absoluteOriginZ=0;
            DirectX::XMFLOAT3 origin{},localOrigin{},localCamera{};
        };
        TerrainSpace GetTerrainSpace(const VoxelTerrain& terrain,const Camera& camera) const;
        bool ready = false;
    };
}
