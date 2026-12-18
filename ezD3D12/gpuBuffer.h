#pragma once
#include <d3d12.h>
#include <wrl/client.h>
#include <cstddef>

namespace ezD3D12
{
    class GraphicsContext;
    // GPU-written structured/raw storage; Buffer remains CPU-writable upload memory.
    class GPUBuffer
    {
    public:
        GPUBuffer(GraphicsContext& graphics, size_t byteCapacity);
        GPUBuffer(const GPUBuffer&) = delete;
        GPUBuffer& operator=(const GPUBuffer&) = delete;
        size_t GetCapacity() const { return m_capacity; }
    private:
        friend class GraphicsContext;
        Microsoft::WRL::ComPtr<ID3D12Resource> m_resource;
        Microsoft::WRL::ComPtr<ID3D12CommandQueue> m_queue;
        D3D12_RESOURCE_STATES m_state = D3D12_RESOURCE_STATE_COMMON;
        size_t m_capacity = 0;
    };
}
