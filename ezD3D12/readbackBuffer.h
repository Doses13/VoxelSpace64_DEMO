#pragma once
#include <memory>
#include <span>
#include <cstddef>

namespace ezD3D12
{
    class GraphicsContext;
    struct ReadbackState;
    // Generic asynchronous GPU -> CPU transfer. Reading never waits.
    class ReadbackBuffer
    {
    public:
        ReadbackBuffer(GraphicsContext& graphics,size_t byteCapacity);
        ReadbackBuffer(const ReadbackBuffer&)=delete;
        ReadbackBuffer& operator=(const ReadbackBuffer&)=delete;
        size_t GetCapacity() const;
        bool IsReady() const;
        bool TryRead(std::span<std::byte> destination,size_t sourceOffset=0) const;
    private:
        friend class GraphicsContext;
        std::shared_ptr<ReadbackState> m_state;
    };
}
