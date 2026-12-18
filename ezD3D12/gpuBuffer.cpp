#include "pch.h"
#include "gpuBuffer.h"
#include "graphicsContext.h"
#include <stdexcept>

ezD3D12::GPUBuffer::GPUBuffer(GraphicsContext& graphics, size_t byteCapacity) : m_capacity(byteCapacity)
{
    if (!graphics.m_initialized)
        throw std::logic_error("Initialize graphics before creating GPU storage.");
    if (!byteCapacity || byteCapacity % 4)
        throw std::invalid_argument("GPU buffer capacity must be a positive multiple of four.");
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_DEFAULT;
    heap.CreationNodeMask = heap.VisibleNodeMask = 1;
    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    desc.Width = byteCapacity;
    desc.Height = desc.DepthOrArraySize = desc.MipLevels = 1;
    desc.SampleDesc.Count = 1;
    desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
    if (FAILED(graphics.GetDevice()->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE,
        &desc, m_state, nullptr, IID_PPV_ARGS(&m_resource))))
        throw std::runtime_error("Failed to create GPU storage buffer.");
    m_queue = graphics.m_commandQueue;
}
