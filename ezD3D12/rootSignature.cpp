#include "pch.h"

#include "RootSignature.h"
#include "GraphicsContext.h"

#include <d3dcompiler.h>
#include <vector>
#include <stdexcept>

using Microsoft::WRL::ComPtr;

namespace ezD3D12
{
    RootSignature::RootSignature(
        GraphicsContext& graphics,
        std::initializer_list<ConstantBufferBinding> bindings,
        std::initializer_list<TextureBinding> textures,
        std::initializer_list<SamplerBinding> samplers,
        std::initializer_list<StorageBufferBinding> buffers
    )
    {
        std::vector<D3D12_ROOT_PARAMETER> parameters;
        parameters.reserve(bindings.size() + textures.size() + buffers.size());

        for (const auto& binding : bindings)
        {
            D3D12_ROOT_PARAMETER parameter = {};

            parameter.ParameterType =
                D3D12_ROOT_PARAMETER_TYPE_CBV;

            parameter.Descriptor.ShaderRegister =
                binding.shaderRegister;

            parameter.Descriptor.RegisterSpace = 0;

            switch (binding.visibility)
            {
            case ShaderStage::Vertex:
                parameter.ShaderVisibility =
                    D3D12_SHADER_VISIBILITY_VERTEX;
                break;

            case ShaderStage::Pixel:
                parameter.ShaderVisibility =
                    D3D12_SHADER_VISIBILITY_PIXEL;
                break;

            default:
                parameter.ShaderVisibility =
                    D3D12_SHADER_VISIBILITY_ALL;
                break;
            }

            parameters.push_back(parameter);
        }

        // Pre-size so range pointers remain stable until serialization finishes.
        std::vector<D3D12_DESCRIPTOR_RANGE> ranges(textures.size());
        size_t textureIndex = 0;
        for (const auto& binding : textures)
        {
            if (!binding.count) throw std::invalid_argument("Texture tables must contain at least one SRV.");
            auto& range = ranges[textureIndex++];
            range.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
            range.NumDescriptors = binding.count;
            range.BaseShaderRegister = binding.shaderRegister;
            range.OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;
            D3D12_ROOT_PARAMETER parameter{};
            parameter.ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
            parameter.DescriptorTable.NumDescriptorRanges = 1;
            parameter.DescriptorTable.pDescriptorRanges = &range;
            parameter.ShaderVisibility = binding.visibility == ShaderStage::Vertex
                ? D3D12_SHADER_VISIBILITY_VERTEX : binding.visibility == ShaderStage::Pixel
                ? D3D12_SHADER_VISIBILITY_PIXEL : D3D12_SHADER_VISIBILITY_ALL;
            parameters.push_back(parameter);
        }

        // Buffer roots follow constant buffers and texture tables.
        for (const auto& binding : buffers)
        {
            D3D12_ROOT_PARAMETER parameter{};
            parameter.ParameterType = binding.access == BufferAccess::ReadWrite
                ? D3D12_ROOT_PARAMETER_TYPE_UAV : D3D12_ROOT_PARAMETER_TYPE_SRV;
            parameter.Descriptor.ShaderRegister = binding.shaderRegister;
            parameter.ShaderVisibility = binding.visibility == ShaderStage::Vertex
                ? D3D12_SHADER_VISIBILITY_VERTEX : binding.visibility == ShaderStage::Pixel
                ? D3D12_SHADER_VISIBILITY_PIXEL : D3D12_SHADER_VISIBILITY_ALL;
            parameters.push_back(parameter);
        }
        std::vector<D3D12_STATIC_SAMPLER_DESC> staticSamplers;
        staticSamplers.reserve(samplers.size());
        for (const auto& binding : samplers)
        {
            D3D12_STATIC_SAMPLER_DESC sampler{};
            sampler.ShaderRegister = binding.shaderRegister;
            sampler.ShaderVisibility = binding.visibility == ShaderStage::Vertex
                ? D3D12_SHADER_VISIBILITY_VERTEX : binding.visibility == ShaderStage::Pixel
                ? D3D12_SHADER_VISIBILITY_PIXEL : D3D12_SHADER_VISIBILITY_ALL;
            sampler.Filter = binding.filter == SamplerFilter::Linear
                ? D3D12_FILTER_MIN_MAG_LINEAR_MIP_POINT : D3D12_FILTER_MIN_MAG_MIP_POINT;
            sampler.AddressU = sampler.AddressV = sampler.AddressW = binding.address == SamplerAddress::Wrap
                ? D3D12_TEXTURE_ADDRESS_MODE_WRAP : D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
            sampler.MaxAnisotropy = 1;
            sampler.ComparisonFunc = D3D12_COMPARISON_FUNC_ALWAYS;
            sampler.MaxLOD = D3D12_FLOAT32_MAX;
            staticSamplers.push_back(sampler);
        }

        // Describe the root signature
        D3D12_ROOT_SIGNATURE_DESC desc = {};

        desc.NumParameters =
            static_cast<UINT>(parameters.size());

        desc.pParameters = parameters.data();

        desc.NumStaticSamplers = static_cast<UINT>(staticSamplers.size());
        desc.pStaticSamplers = staticSamplers.data();

        desc.Flags =
            D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;

        // Serialize
        ComPtr<ID3DBlob> blob;
        ComPtr<ID3DBlob> errors;

        HRESULT hr = D3D12SerializeRootSignature(
            &desc,
            D3D_ROOT_SIGNATURE_VERSION_1,
            &blob,
            &errors
        );

        if (FAILED(hr))
        {
            if (errors)
            {
                OutputDebugStringA(
                    static_cast<const char*>(
                        errors->GetBufferPointer()
                        )
                );
            }

            throw std::runtime_error(
                "Failed to serialize root signature."
            );
        }

        // Create native root signature
        hr = graphics.GetDevice()->CreateRootSignature(
            0,
            blob->GetBufferPointer(),
            blob->GetBufferSize(),
            IID_PPV_ARGS(&m_rootSignature)
        );

        if (FAILED(hr))
        {
            throw std::runtime_error(
                "Failed to create root signature."
            );
        }
    }
}
