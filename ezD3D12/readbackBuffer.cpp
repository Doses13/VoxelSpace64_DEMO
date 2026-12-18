#include "pch.h"
#include "readbackBuffer.h"
#include "readbackState.h"
#include "graphicsContext.h"
#include <stdexcept>
#include <cstring>
#include <limits>

ezD3D12::ReadbackBuffer::ReadbackBuffer(GraphicsContext& graphics,size_t capacity)
    :m_state(std::make_shared<ReadbackState>())
{
    if(!graphics.m_initialized) throw std::logic_error("Initialize graphics before creating readback storage.");
    if(!capacity) throw std::invalid_argument("Readback storage cannot be empty.");
    D3D12_HEAP_PROPERTIES heap{}; heap.Type=D3D12_HEAP_TYPE_READBACK;
    heap.CreationNodeMask=heap.VisibleNodeMask=1;
    D3D12_RESOURCE_DESC desc{}; desc.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;
    desc.Width=capacity; desc.Height=desc.DepthOrArraySize=desc.MipLevels=1;
    desc.SampleDesc.Count=1; desc.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    if(FAILED(graphics.GetDevice()->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&desc,
        D3D12_RESOURCE_STATE_COPY_DEST,nullptr,IID_PPV_ARGS(&m_state->resource))))
        throw std::runtime_error("Failed to create readback storage.");
    m_state->capacity=capacity; m_state->queue=graphics.m_commandQueue; m_state->fence=graphics.m_fence;
}
size_t ezD3D12::ReadbackBuffer::GetCapacity() const {return m_state->capacity;}
bool ezD3D12::ReadbackBuffer::IsReady() const
{
    const auto completed=m_state->fence->GetCompletedValue();
    return !m_state->recording && m_state->completion && completed!=UINT64_MAX && completed>=m_state->completion;
}
bool ezD3D12::ReadbackBuffer::TryRead(std::span<std::byte> destination,size_t sourceOffset) const
{
    if(destination.empty() || sourceOffset>m_state->capacity || destination.size()>m_state->capacity-sourceOffset)
        throw std::invalid_argument("Readback range exceeds storage capacity.");
    if(!IsReady()) return false;
    D3D12_RANGE range{sourceOffset,sourceOffset+destination.size()}; void* data=nullptr;
    if(FAILED(m_state->resource->Map(0,&range,&data))) throw std::runtime_error("Failed to map readback storage.");
    std::memcpy(destination.data(),static_cast<const std::byte*>(data)+sourceOffset,destination.size());
    const D3D12_RANGE written{0,0}; m_state->resource->Unmap(0,&written); return true;
}
