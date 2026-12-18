#pragma once

#include <d3d12.h>
#include <wrl/client.h>

#include <cstddef>
#include <cstdint>

namespace ezD3D12
{
    class GraphicsContext;

    class Buffer
    {
    public:
        static constexpr size_t ConstantAlignment = 256;

        Buffer(
            GraphicsContext& graphics,
            size_t capacity,
            size_t alignment = 1
        );

        ~Buffer();

        Buffer(const Buffer&) = delete;
        Buffer& operator=(const Buffer&) = delete;

        // Write arbitrary bytes into the buffer.
        void SetData(
            const void* data,
            size_t size,
            size_t offset = 0
        );

        // Retrieve the underlying GPU resource.
        ID3D12Resource* GetNative() const;

        // GPU address, optionally with a byte offset.
        D3D12_GPU_VIRTUAL_ADDRESS GetGPUAddress(
            size_t offset = 0
        ) const;

        size_t GetCapacity() const;
        size_t GetSize() const;

    private:
        Microsoft::WRL::ComPtr<ID3D12Resource> m_resource;

        void* m_mappedData = nullptr;

        size_t m_capacity = 0;
        size_t m_size = 0;
    };
}