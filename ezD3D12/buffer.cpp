#include "pch.h"

#include "Buffer.h"
#include "GraphicsContext.h"

#include <algorithm>
#include <cstring>
#include <limits>
#include <stdexcept>

namespace ezD3D12
{
    Buffer::Buffer(
        GraphicsContext& graphics,
        size_t capacity,
        size_t alignment
    )
    {
        if (capacity == 0)
            throw std::invalid_argument(
                "Buffer capacity cannot be zero."
            );

        if (alignment == 0 ||
            (alignment & (alignment - 1)) != 0)
        {
            throw std::invalid_argument(
                "Buffer alignment must be a power of two."
            );
        }

        // Round the requested size up to alignment.
        if (capacity > std::numeric_limits<size_t>::max() - (alignment - 1))
        {
            throw std::overflow_error(
                "Buffer capacity overflow."
            );
        }

        m_capacity =
            (capacity + alignment - 1) & ~(alignment - 1);

        // UPLOAD memory: writable by CPU, readable by GPU.
        D3D12_HEAP_PROPERTIES heapProps = {};

        heapProps.Type = D3D12_HEAP_TYPE_UPLOAD;
        heapProps.CreationNodeMask = 1;
        heapProps.VisibleNodeMask = 1;

        // Generic buffer resource description.
        D3D12_RESOURCE_DESC desc = {};

        desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        desc.Alignment = 0;
        desc.Width = static_cast<UINT64>(m_capacity);
        desc.Height = 1;
        desc.DepthOrArraySize = 1;
        desc.MipLevels = 1;
        desc.Format = DXGI_FORMAT_UNKNOWN;
        desc.SampleDesc.Count = 1;
        desc.SampleDesc.Quality = 0;
        desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        desc.Flags = D3D12_RESOURCE_FLAG_NONE;

        // Allocate the buffer.
        HRESULT hr = graphics.GetDevice()->CreateCommittedResource(
            &heapProps,
            D3D12_HEAP_FLAG_NONE,
            &desc,
            D3D12_RESOURCE_STATE_GENERIC_READ,
            nullptr,
            IID_PPV_ARGS(&m_resource)
        );

        if (FAILED(hr))
            throw std::runtime_error(
                "Failed to create GPU buffer."
            );

        // Map once and keep it mapped.
        D3D12_RANGE readRange = { 0, 0 };

        hr = m_resource->Map(
            0,
            &readRange,
            &m_mappedData
        );

        if (FAILED(hr))
            throw std::runtime_error(
                "Failed to map GPU buffer."
            );
    }


    Buffer::~Buffer()
    {
        if (m_mappedData)
        {
            m_resource->Unmap(0, nullptr);
            m_mappedData = nullptr;
        }

        // ComPtr automatically releases m_resource.
    }


    void Buffer::SetData(
        const void* data,
        size_t size,
        size_t offset
    )
    {
        if (offset > m_capacity ||
            size > m_capacity - offset)
        {
            throw std::out_of_range(
                "Buffer write exceeds capacity."
            );
        }

        if (size == 0)
            return;

        if (!data)
            throw std::invalid_argument(
                "Buffer data pointer is null."
            );

        // Copy into the mapped region.
        std::memcpy(
            static_cast<uint8_t*>(m_mappedData) + offset,
            data,
            size
        );

        m_size = std::max(
            m_size,
            offset + size
        );
    }


    ID3D12Resource* Buffer::GetNative() const
    {
        return m_resource.Get();
    }


    D3D12_GPU_VIRTUAL_ADDRESS Buffer::GetGPUAddress(
        size_t offset
    ) const
    {
        if (offset >= m_capacity)
        {
            throw std::out_of_range(
                "GPU address offset exceeds buffer capacity."
            );
        }

        return m_resource->GetGPUVirtualAddress() + offset;
    }


    size_t Buffer::GetCapacity() const
    {
        return m_capacity;
    }


    size_t Buffer::GetSize() const
    {
        return m_size;
    }
}