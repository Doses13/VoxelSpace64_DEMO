#pragma once

#include <d3d12.h>
#include <wrl/client.h>

#include <filesystem>
#include <string>
#include <vector>

namespace ezD3D12
{
    class GraphicsContext;
    class RootSignature;

    enum class VertexFormat
    {
        Float2,
        Float3,
        Float4
    };

    struct VertexElement
    {
        std::string semantic;
        UINT offset = 0;
        VertexFormat format = VertexFormat::Float3;
        UINT semanticIndex = 0;
        UINT inputSlot = 0;
        bool perInstance = false;
    };

    struct PipelineDesc
    {
        std::filesystem::path vertexShader;
        std::filesystem::path pixelShader;

        std::vector<VertexElement> vertexLayout;
        enum class Topology { Triangles, Lines, TriangleStrip };
        enum class Fill { Solid, Wireframe };
        Topology topology = Topology::Triangles;
        Fill fill = Fill::Solid;
        bool reverseDepth = false; // GREATER instead of LESS; clear depth to zero.
        bool depthOnly = false;    // Offscreen depth pass with no color attachment.
        bool disableDepth = false; // Fullscreen composite, preserving scene depth.
    };

    class ComputePipeline
    {
    public:
        ComputePipeline(GraphicsContext& graphics, const RootSignature& rootSignature,
            const std::filesystem::path& shader);
        void Bind(GraphicsContext& graphics) const;
    private:
        const RootSignature* m_rootSignature = nullptr;
        Microsoft::WRL::ComPtr<ID3D12PipelineState> m_pipelineState;
    };

    class Pipeline
    {
    public:
        Pipeline(
            GraphicsContext& graphics,
            const RootSignature& rootSignature,
            const PipelineDesc& desc
        );

        void Bind(GraphicsContext& graphics) const;

        ID3D12PipelineState* GetNative() const
        {
            return m_pipelineState.Get();
        }

    private:
        const RootSignature* m_rootSignature = nullptr;
        PipelineDesc::Topology m_topology = PipelineDesc::Topology::Triangles;

        Microsoft::WRL::ComPtr<ID3D12PipelineState> m_pipelineState;
    };

}
