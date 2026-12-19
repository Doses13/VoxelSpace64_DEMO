#include "pch.h"
#include "texture2D.h"
#include "graphicsContext.h"
#include <stdexcept>

namespace ezD3D12
{
    Texture2D::Texture2D(GraphicsContext& graphics, unsigned int width,
        unsigned int height, TextureFormat format)
        : m_width(width), m_height(height), m_format(format)
    {
        if (!graphics.m_initialized)
            throw std::logic_error("Initialize graphics before creating textures.");
        if (!width || !height || width > D3D12_REQ_TEXTURE2D_U_OR_V_DIMENSION ||
            height > D3D12_REQ_TEXTURE2D_U_OR_V_DIMENSION)
            throw std::invalid_argument("Invalid 2D texture dimensions.");

        DXGI_FORMAT nativeFormat;
        switch (format)
        {
        case TextureFormat::R8_UNorm: nativeFormat = DXGI_FORMAT_R8_UNORM; m_bytesPerPixel = 1; break;
        case TextureFormat::R8_UInt: nativeFormat = DXGI_FORMAT_R8_UINT; m_bytesPerPixel = 1; break;
        case TextureFormat::R16_UNorm: nativeFormat = DXGI_FORMAT_R16_UNORM; m_bytesPerPixel = 2; break;
        case TextureFormat::RG16_Float: nativeFormat = DXGI_FORMAT_R16G16_FLOAT; m_bytesPerPixel = 4; break;
        case TextureFormat::Depth32:
        case TextureFormat::R32_Float: nativeFormat = DXGI_FORMAT_R32_FLOAT; m_bytesPerPixel = 4; break;
        case TextureFormat::RGBA8_UNorm: nativeFormat = DXGI_FORMAT_R8G8B8A8_UNORM; m_bytesPerPixel = 4; break;
        default: throw std::invalid_argument("Unsupported texture format.");
        }
        m_device = graphics.GetDevice();
        m_queue = graphics.m_commandQueue;
        D3D12_FEATURE_DATA_FORMAT_SUPPORT support{ nativeFormat };
        if (FAILED(m_device->CheckFeatureSupport(D3D12_FEATURE_FORMAT_SUPPORT, &support, sizeof(support))) ||
            !(support.Support1 & D3D12_FORMAT_SUPPORT1_TEXTURE2D) ||
            !(support.Support1 & D3D12_FORMAT_SUPPORT1_SHADER_LOAD))
            throw std::runtime_error("Texture format does not support shader loads.");

        D3D12_HEAP_PROPERTIES heap{};
        heap.Type = D3D12_HEAP_TYPE_DEFAULT;
        heap.CreationNodeMask = heap.VisibleNodeMask = 1;
        D3D12_RESOURCE_DESC desc{};
        desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        desc.Width = width;
        desc.Height = height;
        desc.DepthOrArraySize = desc.MipLevels = 1;
        desc.Format = nativeFormat;
        if (format == TextureFormat::Depth32)
        {
            desc.Format = DXGI_FORMAT_R32_TYPELESS;
            desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;
        }
        desc.SampleDesc.Count = 1;
        if (FAILED(m_device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE,
            &desc, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&m_resource))))
            throw std::runtime_error("Failed to create GPU texture.");

        // CPU descriptor is copied into a frame-owned GPU heap when bound.
        D3D12_DESCRIPTOR_HEAP_DESC heapDesc{};
        heapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
        heapDesc.NumDescriptors = 1;
        if (FAILED(m_device->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&m_srvHeap))))
            throw std::runtime_error("Failed to create texture descriptor.");
        D3D12_SHADER_RESOURCE_VIEW_DESC srv{};
        srv.Format = nativeFormat;
        srv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        srv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        srv.Texture2D.MipLevels = 1;
        m_device->CreateShaderResourceView(m_resource.Get(), &srv, m_srvHeap->GetCPUDescriptorHandleForHeapStart());
        if (format == TextureFormat::Depth32)
        {
            heapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_DSV;
            if (FAILED(m_device->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&m_dsvHeap))))
                throw std::runtime_error("Failed to create depth descriptor.");
            D3D12_DEPTH_STENCIL_VIEW_DESC dsv{};
            dsv.Format = DXGI_FORMAT_D32_FLOAT;
            dsv.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;
            m_device->CreateDepthStencilView(m_resource.Get(), &dsv, m_dsvHeap->GetCPUDescriptorHandleForHeapStart());
        }
    }
}
