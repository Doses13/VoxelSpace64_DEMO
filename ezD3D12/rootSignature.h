#pragma once

#include <d3d12.h>
#include <wrl/client.h>
#include <initializer_list>

namespace ezD3D12
{
    class GraphicsContext;

    enum class ShaderStage
    {
        All,
        Vertex,
        Pixel
    };

    struct ConstantBufferBinding
    {
        UINT shaderRegister = 0;
        ShaderStage visibility = ShaderStage::All;
    };

    struct TextureBinding
    {
        UINT shaderRegister = 0; // t-register in HLSL
        ShaderStage visibility = ShaderStage::All;
        UINT count = 1; // Contiguous SRVs, for Texture2D arrays in a shader.
    };

    enum class SamplerFilter { Point, Linear };
    enum class BufferAccess { ReadOnly, ReadWrite };
    struct StorageBufferBinding
    {
        UINT shaderRegister = 0;
        ShaderStage visibility = ShaderStage::All;
        BufferAccess access = BufferAccess::ReadOnly;
    };
    enum class SamplerAddress { Clamp, Wrap };

    struct SamplerBinding
    {
        UINT shaderRegister = 0; // s-register; static samplers use no root parameter.
        ShaderStage visibility = ShaderStage::All;
        SamplerFilter filter = SamplerFilter::Linear;
        SamplerAddress address = SamplerAddress::Clamp;
    };

    class RootSignature
    {
    public:
        RootSignature(
            GraphicsContext& graphics,
            std::initializer_list<ConstantBufferBinding> bindings,
            std::initializer_list<TextureBinding> textures = {},
            std::initializer_list<SamplerBinding> samplers = {},
            std::initializer_list<StorageBufferBinding> buffers = {}
        );

        ID3D12RootSignature* GetNative() const
        {
            return m_rootSignature.Get();
        }

    private:
        Microsoft::WRL::ComPtr<ID3D12RootSignature> m_rootSignature;
    };
}
