#pragma once

#include <d3d12.h>
#include <wrl/client.h>
#include <cstddef>

namespace ezD3D12
{
    class GraphicsContext;

    enum class TextureFormat
    {
        R8_UNorm,
        R8_UInt,
        R16_UNorm,
        R32_Float,
        RG16_Float,
        RGBA8_UNorm,
        Depth32
    };

    // Single-mip GPU texture. Upload raw pixels through GraphicsContext::UploadTexture.
    // No image decoding, terrain interpretation, or automatic format conversion.
    class Texture2D
    {
    public:
        Texture2D(GraphicsContext& graphics, unsigned int width,
            unsigned int height, TextureFormat format);
        Texture2D(const Texture2D&) = delete;
        Texture2D& operator=(const Texture2D&) = delete;

        unsigned int GetWidth() const { return m_width; }
        unsigned int GetHeight() const { return m_height; }
        TextureFormat GetFormat() const { return m_format; }
        size_t GetBytesPerPixel() const { return m_bytesPerPixel; }

    private:
        friend class GraphicsContext;
        Microsoft::WRL::ComPtr<ID3D12Device> m_device;
        // This version orders uploads and draws on one owning direct queue.
        Microsoft::WRL::ComPtr<ID3D12CommandQueue> m_queue;
        Microsoft::WRL::ComPtr<ID3D12Resource> m_resource;
        Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> m_srvHeap;
        Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> m_dsvHeap;
        unsigned int m_width = 0;
        unsigned int m_height = 0;
        TextureFormat m_format{};
        size_t m_bytesPerPixel = 0;
        bool m_uploaded = false;
    };
}
