#include "pch.h"

#include "Pipeline.h"
#include "GraphicsContext.h"
#include "RootSignature.h"

#include <fstream>
#include <stdexcept>
#include <cstdint>
#include <climits>

namespace ezD3D12
{
    static std::vector<uint8_t> LoadShader(
        const std::filesystem::path& shaderPath
    )
    {
        std::filesystem::path path = shaderPath;

        // Relative shader paths are resolved beside the executable.
        if (!path.is_absolute())
        {
            wchar_t modulePath[MAX_PATH] = {};

            DWORD length = GetModuleFileNameW(
                nullptr,
                modulePath,
                MAX_PATH
            );

            if (length == 0 || length >= MAX_PATH)
                throw std::runtime_error("Cannot locate executable.");

            path = std::filesystem::path(modulePath)
                .parent_path() / path;
        }

        std::ifstream file(
            path,
            std::ios::binary | std::ios::ate
        );

        if (!file)
            throw std::runtime_error("Cannot open shader.");

        std::streamsize size = file.tellg();

        if (size <= 0)
            throw std::runtime_error("Invalid shader file.");

        std::vector<uint8_t> data(
            static_cast<size_t>(size)
        );

        file.seekg(0);

        if (!file.read(
            reinterpret_cast<char*>(data.data()),
            size
        ))
        {
            throw std::runtime_error("Failed reading shader.");
        }

        return data;
    }

    static DXGI_FORMAT GetDXGIFormat(VertexFormat format)
    {
        switch (format)
        {
        case VertexFormat::Float2:
            return DXGI_FORMAT_R32G32_FLOAT;

        case VertexFormat::Float3:
            return DXGI_FORMAT_R32G32B32_FLOAT;

        case VertexFormat::Float4:
            return DXGI_FORMAT_R32G32B32A32_FLOAT;
        }

        throw std::runtime_error("Unsupported vertex format.");
    }

    Pipeline::Pipeline(
        GraphicsContext& graphics,
        const RootSignature& rootSignature,
        const PipelineDesc& desc
    )
        : m_rootSignature(&rootSignature), m_topology(desc.topology)
    {
        // Load shader bytecode
        auto vs = LoadShader(desc.vertexShader);
        auto ps = LoadShader(desc.pixelShader);

        // Convert vertex layout
        std::vector<D3D12_INPUT_ELEMENT_DESC> inputLayout;

        inputLayout.reserve(desc.vertexLayout.size());

        for (const auto& element : desc.vertexLayout)
        {
            D3D12_INPUT_ELEMENT_DESC input = {};

            input.SemanticName = element.semantic.c_str();
            input.SemanticIndex = element.semanticIndex;
            input.Format = GetDXGIFormat(element.format);
            input.InputSlot = element.inputSlot;
            input.AlignedByteOffset = element.offset;

            input.InputSlotClass =
                element.perInstance ? D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA :
                D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA;

            input.InstanceDataStepRate = element.perInstance ? 1 : 0;

            inputLayout.push_back(input);
        }

        // Rasterizer
        D3D12_RASTERIZER_DESC rasterizer = {};

        rasterizer.FillMode = desc.fill == PipelineDesc::Fill::Wireframe
            ? D3D12_FILL_MODE_WIREFRAME : D3D12_FILL_MODE_SOLID;
        rasterizer.CullMode = D3D12_CULL_MODE_NONE;
        rasterizer.FrontCounterClockwise = FALSE;
        rasterizer.DepthClipEnable = TRUE;

        // Blending
        D3D12_BLEND_DESC blend = {};

        auto& rt = blend.RenderTarget[0];

        rt.BlendEnable = FALSE;
        rt.LogicOpEnable = FALSE;

        rt.SrcBlend = D3D12_BLEND_ONE;
        rt.DestBlend = D3D12_BLEND_ZERO;
        rt.BlendOp = D3D12_BLEND_OP_ADD;

        rt.SrcBlendAlpha = D3D12_BLEND_ONE;
        rt.DestBlendAlpha = D3D12_BLEND_ZERO;
        rt.BlendOpAlpha = D3D12_BLEND_OP_ADD;

        rt.LogicOp = D3D12_LOGIC_OP_NOOP;
        rt.RenderTargetWriteMask =
            D3D12_COLOR_WRITE_ENABLE_ALL;

        // Depth stencil
        D3D12_DEPTH_STENCIL_DESC depthStencil = {};

        depthStencil.DepthEnable = !desc.disableDepth;
        depthStencil.DepthWriteMask = desc.disableDepth ? D3D12_DEPTH_WRITE_MASK_ZERO : D3D12_DEPTH_WRITE_MASK_ALL;

        depthStencil.DepthFunc =
            desc.reverseDepth ? D3D12_COMPARISON_FUNC_GREATER : D3D12_COMPARISON_FUNC_LESS;

        depthStencil.StencilEnable = FALSE;

        // PSO description
        D3D12_GRAPHICS_PIPELINE_STATE_DESC pso = {};

        pso.pRootSignature = rootSignature.GetNative();

        pso.VS = { vs.data(), vs.size() };
        pso.PS = { ps.data(), ps.size() };

        pso.InputLayout = {
            inputLayout.data(),
            static_cast<UINT>(inputLayout.size())
        };

        pso.RasterizerState = rasterizer;
        pso.BlendState = blend;
        pso.DepthStencilState = depthStencil;

        pso.PrimitiveTopologyType =
            desc.topology == PipelineDesc::Topology::Lines
            ? D3D12_PRIMITIVE_TOPOLOGY_TYPE_LINE : D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;

        pso.NumRenderTargets = desc.depthOnly ? 0 : 1;
        pso.RTVFormats[0] = desc.depthOnly ? DXGI_FORMAT_UNKNOWN : DXGI_FORMAT_R8G8B8A8_UNORM;
        pso.DSVFormat = GraphicsContext::DepthFormat;

        pso.SampleDesc.Count = 1;
        pso.SampleDesc.Quality = 0;

        pso.SampleMask = UINT_MAX;

        // Create PSO
        HRESULT hr = graphics.GetDevice()
            ->CreateGraphicsPipelineState(
                &pso,
                IID_PPV_ARGS(&m_pipelineState)
            );

        if (FAILED(hr))
        {
            throw std::runtime_error(
                "Failed to create graphics pipeline state."
            );
        }

        m_pipelineState->SetName(L"ezD3D12 Pipeline");
    }

    void Pipeline::Bind(GraphicsContext& graphics) const
    {
        graphics.m_computeBound = false;
        auto* commandList = graphics.GetCommandList();

        commandList->SetGraphicsRootSignature(
            m_rootSignature->GetNative()
        );

        commandList->SetPipelineState(
            m_pipelineState.Get()
        );
        commandList->IASetPrimitiveTopology(m_topology == PipelineDesc::Topology::Lines
            ? D3D_PRIMITIVE_TOPOLOGY_LINELIST : m_topology == PipelineDesc::Topology::TriangleStrip
            ? D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP : D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    }

    ComputePipeline::ComputePipeline(GraphicsContext& graphics, const RootSignature& rootSignature,
        const std::filesystem::path& shader) : m_rootSignature(&rootSignature)
    {
        const auto bytecode = LoadShader(shader);
        D3D12_COMPUTE_PIPELINE_STATE_DESC desc{};
        desc.pRootSignature = rootSignature.GetNative();
        desc.CS = { bytecode.data(), bytecode.size() };
        if (FAILED(graphics.GetDevice()->CreateComputePipelineState(&desc, IID_PPV_ARGS(&m_pipelineState))))
            throw std::runtime_error("Failed to create compute pipeline.");
    }

    void ComputePipeline::Bind(GraphicsContext& graphics) const
    {
        graphics.m_computeBound = true;
        graphics.GetCommandList()->SetComputeRootSignature(m_rootSignature->GetNative());
        graphics.GetCommandList()->SetPipelineState(m_pipelineState.Get());
    }
}
