#include "pch.h"

#include "GraphicsContext.h"
#include "buffer.h"
#include "texture2D.h"
#include "gpuBuffer.h"
#include "readbackBuffer.h"
#include "readbackState.h"
#include "rootSignature.h"

#include <d3d12.h>
#include <d3d12sdklayers.h>

#include <string>
#include <limits>
#include <memory>
#include <stdexcept>
#include <cstring>
#include <cmath>

using Microsoft::WRL::ComPtr;

namespace ezD3D12
{
    void GraphicsContext::EnableGPUTiming(bool enabled)
    {
        if (m_initialized || m_recording) throw std::logic_error("Configure GPU timing before initialization.");
        m_gpuTimingEnabled=enabled;
    }

    std::optional<double> GraphicsContext::GetLastGPUTimeMilliseconds() const
    {
        if (!m_timestampReadback || !m_timestampFrequency || !m_fence) return {};
        const UINT64 completed=m_fence->GetCompletedValue();
        UINT slot=0; UINT64 latest=0;
        for (UINT i=0;i<FramesInFlight;++i)
            if (m_frames[i].fenceValue>latest && m_frames[i].fenceValue<=completed) {slot=i;latest=m_frames[i].fenceValue;}
        if (!latest) return {};
        D3D12_RANGE read{size_t(slot)*16,size_t(slot+1)*16};
        void* mapped=nullptr;
        if (FAILED(m_timestampReadback->Map(0,&read,&mapped))) return {};
        UINT64 stamps[2]; std::memcpy(stamps,static_cast<unsigned char*>(mapped)+read.Begin,sizeof(stamps));
        const D3D12_RANGE written{0,0}; m_timestampReadback->Unmap(0,&written);
        return double(stamps[1]-stamps[0])*1000.0/m_timestampFrequency;
    }

    void GraphicsContext::SetDepthClearValue(float depth)
    {
        if (m_initialized || m_recording)
            throw std::logic_error("Configure the depth clear value before initialization.");
        if (!std::isfinite(depth) || depth<0 || depth>1)
            throw std::invalid_argument("Depth clear value must be between zero and one.");
        m_depthClearValue=depth;
    }
    bool GraphicsContext::Initialize(HWND hwnd)
    {
        Shutdown();
        // Debug layer

#ifdef _DEBUG
        ComPtr<ID3D12Debug> debugController;

        if (SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&debugController))))
        {
            debugController->EnableDebugLayer();

            OutputDebugStringW(L"D3D12 debug layer enabled.\n");
        }
        else
        {
            OutputDebugStringW(L"Warning: D3D12 debug layer unavailable.\n");
        }
#endif

        m_hwnd = hwnd;

        HRESULT hr;
        
		// Create DXGI Factory

		hr = CreateDXGIFactory2(0, IID_PPV_ARGS(&m_factory));
		if (FAILED(hr))
            return false;

		// Enumerate adapters and select a suitable one

        for (UINT index = 0; ; ++index)
        {
            ComPtr<IDXGIAdapter1> adapter;

            HRESULT result = m_factory->EnumAdapterByGpuPreference(index, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE, IID_PPV_ARGS(&adapter));

            if (result == DXGI_ERROR_NOT_FOUND)
                break;

            if (FAILED(result))
                return false;

            DXGI_ADAPTER_DESC1 desc = {};
            if (FAILED(adapter->GetDesc1(&desc)))
                return false;

            if (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)
                continue;

            HRESULT support = D3D12CreateDevice(adapter.Get(), D3D_FEATURE_LEVEL_11_0, __uuidof(ID3D12Device), nullptr);

            if (SUCCEEDED(support))
            {
                m_adapter = adapter;
                break;
            }
        }

        if (!m_adapter)
            return false;

		// Device creation

        hr = D3D12CreateDevice(m_adapter.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&m_device));

        if (FAILED(hr))
        {
            OutputDebugStringW(L"Failed to create D3D12 device.\n");

            return false;
        }

        m_device->SetName(L"ezD3D12 Graphics Device");

        OutputDebugStringW(L"D3D12 device created successfully.\n");

#ifdef _DEBUG
        ComPtr<ID3D12InfoQueue> infoQueue;

        if (SUCCEEDED(m_device.As(&infoQueue)))
        {
            infoQueue->SetBreakOnSeverity(D3D12_MESSAGE_SEVERITY_CORRUPTION, TRUE);

            infoQueue->SetBreakOnSeverity(D3D12_MESSAGE_SEVERITY_ERROR, TRUE);
        }
#endif

        // Create command queue (DIRECT)

        D3D12_COMMAND_QUEUE_DESC queueDesc = {};

        queueDesc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
        queueDesc.Priority = D3D12_COMMAND_QUEUE_PRIORITY_NORMAL;
        queueDesc.Flags = D3D12_COMMAND_QUEUE_FLAG_NONE;
        queueDesc.NodeMask = 0;

        hr = m_device->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&m_commandQueue));

        if (FAILED(hr))
        {
            OutputDebugStringW(L"Failed to create D3D12 command queue.\n");

            return false;
        }

        m_commandQueue->SetName(L"ezD3D12 Main Graphics Queue");

        OutputDebugStringW(L"D3D12 command queue created successfully.\n");

        if (!CreateSwapChainAndRTVs())
        {
            OutputDebugStringW(L"Failed to initialize swap chain and RTVs.\n");

            return false;
        }

        if (!CreateDepthBuffers())
        {
            OutputDebugStringW(L"Failed to create depth buffers.\n");
            return false;
        }

        if (!CreateFrameResources())
        {
            OutputDebugStringW(L"Failed to create frame resources.\n");

            return false;
        }

        D3D12_INDIRECT_ARGUMENT_DESC drawArgument{};
        drawArgument.Type = D3D12_INDIRECT_ARGUMENT_TYPE_DRAW;
        D3D12_COMMAND_SIGNATURE_DESC signature{};
        signature.ByteStride = sizeof(D3D12_DRAW_ARGUMENTS);
        signature.NumArgumentDescs = 1;
        signature.pArgumentDescs = &drawArgument;
        if (FAILED(m_device->CreateCommandSignature(&signature, nullptr, IID_PPV_ARGS(&m_drawSignature))))
            return false;
        if (m_gpuTimingEnabled)
        {
            D3D12_QUERY_HEAP_DESC query{}; query.Type=D3D12_QUERY_HEAP_TYPE_TIMESTAMP; query.Count=FramesInFlight*2;
            if (FAILED(m_device->CreateQueryHeap(&query,IID_PPV_ARGS(&m_timestampHeap))) ||
                FAILED(m_commandQueue->GetTimestampFrequency(&m_timestampFrequency))) return false;
            D3D12_HEAP_PROPERTIES heap{}; heap.Type=D3D12_HEAP_TYPE_READBACK; heap.CreationNodeMask=heap.VisibleNodeMask=1;
            D3D12_RESOURCE_DESC buffer{}; buffer.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER; buffer.Width=FramesInFlight*16;
            buffer.Height=buffer.DepthOrArraySize=buffer.MipLevels=1; buffer.SampleDesc.Count=1; buffer.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
            if (FAILED(m_device->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&buffer,D3D12_RESOURCE_STATE_COPY_DEST,
                nullptr,IID_PPV_ARGS(&m_timestampReadback)))) return false;
        }
        // Initialization successful
        m_initialized = true;

        return true;
    }

    bool GraphicsContext::CreateSwapChainAndRTVs()
    {
        // Get window client dimensions
        RECT clientRect = {};

        if (!GetClientRect(m_hwnd, &clientRect))
            return false;

        m_width = clientRect.right - clientRect.left;
        m_height = clientRect.bottom - clientRect.top;

        if (m_width == 0 || m_height == 0)
            return false;

        // Describe the swap chain
        DXGI_SWAP_CHAIN_DESC1 swapDesc = {};
        BOOL allowTearing=FALSE;
        m_tearingSupported=SUCCEEDED(m_factory->CheckFeatureSupport(
            DXGI_FEATURE_PRESENT_ALLOW_TEARING,&allowTearing,sizeof(allowTearing))) && allowTearing;

        swapDesc.Width = m_width;
        swapDesc.Height = m_height;
        swapDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;

        swapDesc.SampleDesc.Count = 1;
        swapDesc.SampleDesc.Quality = 0;

        swapDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        swapDesc.BufferCount = BufferCount;

        swapDesc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        swapDesc.Scaling = DXGI_SCALING_STRETCH;
        swapDesc.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
        swapDesc.Flags = m_tearingSupported ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0;

        // Create the swap chain
        ComPtr<IDXGISwapChain1> swapChain1;

        HRESULT hr = m_factory->CreateSwapChainForHwnd(
            m_commandQueue.Get(),
            m_hwnd,
            &swapDesc,
            nullptr,
            nullptr,
            swapChain1.GetAddressOf()
        );

        if (FAILED(hr))
            return false;

        // Obtain IDXGISwapChain3
        hr = swapChain1.As(&m_swapChain);

        if (FAILED(hr))
            return false;

        // Disable DXGI automatic Alt+Enter behavior
        m_factory->MakeWindowAssociation(m_hwnd, DXGI_MWA_NO_ALT_ENTER);

        m_swapChain->SetPrivateData(WKPDID_D3DDebugObjectNameW, sizeof(L"Main Swap Chain"), L"Main Swap Chain");

        OutputDebugStringW(L"Swap chain created.\n");
        return CreateRenderTargets();
    }

    void GraphicsContext::ResizeToClient()
    {
        RECT client{};
        if (!m_initialized || m_recording) throw std::logic_error("Resize between frames.");
        if (!GetClientRect(m_hwnd,&client) || client.right<=0 || client.bottom<=0) return;
        UINT width=UINT(client.right), height=UINT(client.bottom);
        if (width==m_width && height==m_height) return;
        if (!WaitForGPU()) throw std::runtime_error("Failed to finish rendering before resize.");
        for (auto& target:m_renderTargets) target.Reset();
        for (auto& frame:m_frames) frame.depthBuffer.Reset();
        m_rtvHeap.Reset();
        m_dsvHeap.Reset();
        m_width=width;
        m_height=height;
        const UINT flags=m_tearingSupported ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0;
        if (FAILED(m_swapChain->ResizeBuffers(BufferCount,width,height,DXGI_FORMAT_UNKNOWN,flags)) ||
            !CreateRenderTargets() || !CreateDepthBuffers())
            throw std::runtime_error("Failed to resize frame buffers.");
    }

    bool GraphicsContext::CreateRenderTargets()
    {
        // Describe RTV descriptor heap
        D3D12_DESCRIPTOR_HEAP_DESC rtvHeapDesc = {};

        rtvHeapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
        rtvHeapDesc.NumDescriptors = BufferCount;
        rtvHeapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
        rtvHeapDesc.NodeMask = 0;

        // Create RTV heap
        HRESULT hr = m_device->CreateDescriptorHeap(&rtvHeapDesc, IID_PPV_ARGS(&m_rtvHeap));

        if (FAILED(hr))
            return false;

        m_rtvHeap->SetName(L"Main RTV Heap");

        // Determine descriptor increment size
        UINT descriptorSize = m_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);

        // First descriptor handle
        D3D12_CPU_DESCRIPTOR_HANDLE handle = m_rtvHeap->GetCPUDescriptorHandleForHeapStart();

        // Retrieve the buffers and create RTVs
        for (UINT i = 0; i < BufferCount; ++i)
        {
            hr = m_swapChain->GetBuffer(i, IID_PPV_ARGS(&m_renderTargets[i]));

            if (FAILED(hr))
                return false;

            m_rtvHandles[i] = handle;

            m_device->CreateRenderTargetView(m_renderTargets[i].Get(), nullptr, handle);

            handle.ptr += descriptorSize;
        }

        OutputDebugStringW(L"Render target views created.\n");

        return true;
    }

    bool GraphicsContext::CreateDepthBuffers()
    {
        D3D12_DESCRIPTOR_HEAP_DESC heapDesc{};
        heapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_DSV;
        heapDesc.NumDescriptors = FramesInFlight;
        if (FAILED(m_device->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&m_dsvHeap))))
            return false;
        m_dsvHeap->SetName(L"Frame Depth Views");

        D3D12_HEAP_PROPERTIES heapProperties{};
        heapProperties.Type = D3D12_HEAP_TYPE_DEFAULT;
        heapProperties.CreationNodeMask = 1;
        heapProperties.VisibleNodeMask = 1;

        D3D12_RESOURCE_DESC depthDesc{};
        depthDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        depthDesc.Width = m_width;
        depthDesc.Height = m_height;
        depthDesc.DepthOrArraySize = 1;
        depthDesc.MipLevels = 1;
        depthDesc.Format = DepthFormat;
        depthDesc.SampleDesc.Count = 1;
        depthDesc.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;

        D3D12_CLEAR_VALUE clearValue{};
        clearValue.Format = DepthFormat;
        clearValue.DepthStencil.Depth = m_depthClearValue;

        D3D12_DEPTH_STENCIL_VIEW_DESC viewDesc{};
        viewDesc.Format = DepthFormat;
        viewDesc.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;

        auto handle = m_dsvHeap->GetCPUDescriptorHandleForHeapStart();
        const UINT increment = m_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_DSV);
        for (UINT index = 0; index < FramesInFlight; ++index)
        {
            auto& frame = m_frames[index];
            if (FAILED(m_device->CreateCommittedResource(
                &heapProperties, D3D12_HEAP_FLAG_NONE, &depthDesc,
                D3D12_RESOURCE_STATE_DEPTH_WRITE, &clearValue,
                IID_PPV_ARGS(&frame.depthBuffer))))
                return false;

            const std::wstring name = L"Frame Depth Buffer " + std::to_wstring(index);
            frame.depthBuffer->SetName(name.c_str());
            frame.dsv = handle;
            m_device->CreateDepthStencilView(frame.depthBuffer.Get(), &viewDesc, handle);
            handle.ptr += increment;
        }
        return true;
    }

    bool GraphicsContext::CreateFrameResources()
    {
        HRESULT hr;
        for (UINT index = 0; index < FramesInFlight; ++index)
        {
            auto& frame = m_frames[index];
            hr = m_device->CreateCommandAllocator(
                D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&frame.allocator));
            if (FAILED(hr))
                return false;

            const std::wstring suffix = std::to_wstring(index);
            frame.allocator->SetName((L"Frame Allocator " + suffix).c_str());
            hr = m_device->CreateCommandList(
                0, D3D12_COMMAND_LIST_TYPE_DIRECT, frame.allocator.Get(),
                nullptr, IID_PPV_ARGS(&frame.commandList));
            if (FAILED(hr))
                return false;

            frame.commandList->SetName((L"Frame Command List " + suffix).c_str());
            // New command lists begin in the recording state.
            if (FAILED(frame.commandList->Close()))
                return false;
            frame.fenceValue = 0;

            D3D12_DESCRIPTOR_HEAP_DESC textureHeapDesc{};
            textureHeapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
            textureHeapDesc.NumDescriptors = TextureBindingsPerFrame;
            textureHeapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
            if (FAILED(m_device->CreateDescriptorHeap(&textureHeapDesc, IID_PPV_ARGS(&frame.textureHeap))))
                return false;
        }

        // Create GPU fence
        m_fenceValue = 0;

        hr = m_device->CreateFence(m_fenceValue, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&m_fence));

        if (FAILED(hr))
            return false;

        m_fence->SetName(L"Main GPU Fence");

        // Create Windows event for fence completion
        m_fenceEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);

        if (!m_fenceEvent)
            return false;

        OutputDebugStringW(L"Frame resources created.\n");

        return true;
    }

    bool GraphicsContext::BeginFrame(const std::array<float, 4>& clearColor)
    {
        if (!m_initialized || m_recording)
            return false;

        auto& frame = m_frames[m_frameIndex];
        // Wait only for the slot being reused, not for the last submitted frame.
        if (!WaitForFence(frame.fenceValue) ||
            FAILED(frame.allocator->Reset()) ||
            FAILED(frame.commandList->Reset(frame.allocator.Get(), nullptr)))
        {
            m_initialized = false;
            return false;
        }

        // This slot's fence completed, so its descriptors and retained uploads
        // can now be reused without affecting other frames still on the GPU.
        frame.textureResources.clear();
        frame.textureDescriptorsUsed = 0;
        m_computeBound = false;
        ID3D12DescriptorHeap* heaps[] = { frame.textureHeap.Get() };
        frame.commandList->SetDescriptorHeaps(1, heaps);

        m_backBufferIndex = m_swapChain->GetCurrentBackBufferIndex();

        D3D12_RESOURCE_BARRIER barrier = {};
        barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barrier.Transition.pResource = m_renderTargets[m_backBufferIndex].Get();
        barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_PRESENT;
        barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
        m_frames[m_frameIndex].commandList->ResourceBarrier(1, &barrier);

        const auto rtv = m_rtvHandles[m_backBufferIndex];
        frame.commandList->OMSetRenderTargets(1, &rtv, FALSE, &frame.dsv);
        m_frames[m_frameIndex].commandList->ClearRenderTargetView(rtv, clearColor.data(), 0, nullptr);
        frame.commandList->ClearDepthStencilView(frame.dsv, D3D12_CLEAR_FLAG_DEPTH, m_depthClearValue, 0, 0, nullptr);

        D3D12_VIEWPORT viewport = {};
        viewport.Width = static_cast<float>(m_width);
        viewport.Height = static_cast<float>(m_height);
        viewport.MaxDepth = 1.0f;
        m_frames[m_frameIndex].commandList->RSSetViewports(1, &viewport);

        D3D12_RECT scissor = { 0, 0, static_cast<LONG>(m_width), static_cast<LONG>(m_height) };
        m_frames[m_frameIndex].commandList->RSSetScissorRects(1, &scissor);

        if (m_timestampHeap) frame.commandList->EndQuery(m_timestampHeap.Get(),D3D12_QUERY_TYPE_TIMESTAMP,m_frameIndex*2);
        m_recording = true;
        ++m_frameSequence;
        return true;
    }

    void GraphicsContext::BindVertexBuffer(
        const Buffer& buffer, size_t stride, size_t vertexCount,
        unsigned int inputSlot, size_t offset)
    {
        if (!m_recording)
            throw std::logic_error("BeginFrame must succeed before binding a vertex buffer.");

        const size_t maxViewSize = std::numeric_limits<UINT>::max();
        if (stride == 0 || stride > D3D12_REQ_MULTI_ELEMENT_STRUCTURE_SIZE_IN_BYTES ||
            vertexCount == 0 || vertexCount > maxViewSize / stride)
        {
            throw std::invalid_argument("Invalid vertex buffer stride or vertex count.");
        }

        const size_t byteSize = stride * vertexCount;
        if (inputSlot >= D3D12_IA_VERTEX_INPUT_RESOURCE_SLOT_COUNT)
            throw std::invalid_argument("Invalid vertex buffer input slot.");
        if (offset > buffer.GetSize() || byteSize > buffer.GetSize() - offset)
            throw std::out_of_range("Vertex buffer view exceeds uploaded data.");

        D3D12_VERTEX_BUFFER_VIEW view = {};
        view.BufferLocation = buffer.GetGPUAddress(offset);
        view.SizeInBytes = static_cast<UINT>(byteSize);
        view.StrideInBytes = static_cast<UINT>(stride);
        m_frames[m_frameIndex].commandList->IASetVertexBuffers(inputSlot, 1, &view);
    }

    void GraphicsContext::BindConstantBuffer(
        unsigned int rootParameterIndex, const Buffer& buffer, size_t offset)
    {
        if (!m_recording)
            throw std::logic_error("BeginFrame must succeed before binding a constant buffer.");

        if (offset % Buffer::ConstantAlignment != 0)
            throw std::invalid_argument("Constant buffer offset must be aligned to 256 bytes.");

        if (offset >= buffer.GetCapacity() ||
            buffer.GetCapacity() - offset < Buffer::ConstantAlignment)
        {
            throw std::out_of_range("Constant buffer binding requires at least 256 allocated bytes.");
        }

        // Constant snapshots can be temporary wrappers; keep their allocation
        // alive until the frame fence completes, just like textures/storage.
        m_frames[m_frameIndex].textureResources.push_back(buffer.GetNative());
        if (m_computeBound)
            m_frames[m_frameIndex].commandList->SetComputeRootConstantBufferView(rootParameterIndex, buffer.GetGPUAddress(offset));
        else
            m_frames[m_frameIndex].commandList->SetGraphicsRootConstantBufferView(rootParameterIndex, buffer.GetGPUAddress(offset));
    }

    void GraphicsContext::UploadTexture(Texture2D& texture, const void* pixels,
        size_t byteCount, size_t sourceRowPitch)
    {
        if (!m_recording)
            throw std::logic_error("BeginFrame must succeed before uploading a texture.");
        if (texture.m_queue.Get() != m_commandQueue.Get())
            throw std::invalid_argument("Texture belongs to another graphics context or initialization.");
        const size_t rowBytes = size_t(texture.m_width) * texture.m_bytesPerPixel;
        if (sourceRowPitch == 0)
            sourceRowPitch = rowBytes;
        if (!pixels || sourceRowPitch < rowBytes)
            throw std::invalid_argument("Invalid texture pixels or row pitch.");
        const size_t previousRows = texture.m_height - 1;
        if (previousRows && sourceRowPitch > (std::numeric_limits<size_t>::max() - rowBytes) / previousRows)
            throw std::overflow_error("Texture source size overflow.");
        if (byteCount < previousRows * sourceRowPitch + rowBytes)
            throw std::out_of_range("Texture upload does not contain all rows.");

        const auto textureDesc = texture.m_resource->GetDesc();
        D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint{};
        UINT64 totalBytes = 0;
        m_device->GetCopyableFootprints(&textureDesc, 0, 1, 0, &footprint, nullptr, nullptr, &totalBytes);
        if (totalBytes == UINT64_MAX || totalBytes > std::numeric_limits<size_t>::max())
            throw std::overflow_error("Texture upload allocation is too large.");

        D3D12_HEAP_PROPERTIES heap{};
        heap.Type = D3D12_HEAP_TYPE_UPLOAD;
        heap.CreationNodeMask = heap.VisibleNodeMask = 1;
        D3D12_RESOURCE_DESC uploadDesc{};
        uploadDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        uploadDesc.Width = totalBytes;
        uploadDesc.Height = uploadDesc.DepthOrArraySize = uploadDesc.MipLevels = 1;
        uploadDesc.SampleDesc.Count = 1;
        uploadDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        ComPtr<ID3D12Resource> upload;
        if (FAILED(m_device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE,
            &uploadDesc, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&upload))))
            throw std::runtime_error("Failed to allocate texture upload memory.");
        void* mapped = nullptr;
        D3D12_RANGE noReads{ 0, 0 };
        if (FAILED(upload->Map(0, &noReads, &mapped)))
            throw std::runtime_error("Failed to map texture upload memory.");
        for (UINT row = 0; row < texture.m_height; ++row)
        {
            std::memcpy(static_cast<unsigned char*>(mapped) + footprint.Offset + size_t(row) * footprint.Footprint.RowPitch,
                static_cast<const unsigned char*>(pixels) + size_t(row) * sourceRowPitch, rowBytes);
        }
        upload->Unmap(0, nullptr);

        auto& frame = m_frames[m_frameIndex];
        // Reserve before recording any commands: allocation failure cannot leave
        // a recorded copy referencing a released upload resource.
        frame.textureResources.reserve(frame.textureResources.size() + 2);
        frame.textureResources.push_back(upload);
        frame.textureResources.push_back(texture.m_resource);
        constexpr auto readState = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE |
            D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
        D3D12_RESOURCE_BARRIER barrier{};
        barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barrier.Transition.pResource = texture.m_resource.Get();
        barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        if (texture.m_uploaded)
        {
            barrier.Transition.StateBefore = readState;
            barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_DEST;
            frame.commandList->ResourceBarrier(1, &barrier);
        }
        D3D12_TEXTURE_COPY_LOCATION source{};
        source.pResource = upload.Get();
        source.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        source.PlacedFootprint = footprint;
        D3D12_TEXTURE_COPY_LOCATION destination{};
        destination.pResource = texture.m_resource.Get();
        destination.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        frame.commandList->CopyTextureRegion(&destination, 0, 0, 0, &source, nullptr);
        barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST;
        barrier.Transition.StateAfter = readState;
        frame.commandList->ResourceBarrier(1, &barrier);
        texture.m_uploaded = true;
    }

    void GraphicsContext::CopyBufferToTexture(Texture2D& texture, GPUBuffer& source, size_t rowPitch)
    {
        CopyBufferToTextureRegion(texture,source,rowPitch,0,0,texture.m_width,texture.m_height);
    }

    void GraphicsContext::CopyBufferToTextureRegion(Texture2D& texture, GPUBuffer& source, size_t rowPitch,
        unsigned int destinationX,unsigned int destinationY,unsigned int width,unsigned int height,
        unsigned int sourceX,unsigned int sourceY)
    {
        if (!m_recording)
            throw std::logic_error("BeginFrame must succeed before copying a GPU buffer to a texture.");
        if (texture.m_queue.Get() != m_commandQueue.Get() || source.m_queue.Get() != m_commandQueue.Get())
            throw std::invalid_argument("Texture and GPU buffer must belong to this graphics context.");
        if (!width || !height || destinationX>texture.m_width || destinationY>texture.m_height ||
            width>texture.m_width-destinationX || height>texture.m_height-destinationY ||
            sourceX>UINT_MAX-width || sourceY>UINT_MAX-height)
            throw std::out_of_range("Texture copy region exceeds its destination or source coordinate range.");
        const size_t rowBytes = size_t(sourceX+width) * texture.m_bytesPerPixel;
        if (rowPitch < rowBytes || rowPitch % D3D12_TEXTURE_DATA_PITCH_ALIGNMENT || rowPitch > UINT_MAX)
            throw std::invalid_argument("Texture copy row pitch must cover a row and be 256-byte aligned.");
        const size_t previousRows = size_t(sourceY)+height-1;
        if (previousRows && rowPitch > (std::numeric_limits<size_t>::max() - rowBytes) / previousRows)
            throw std::overflow_error("GPU texture copy size overflow.");
        if (source.m_capacity < previousRows * rowPitch + rowBytes)
            throw std::out_of_range("GPU buffer does not contain every texture row.");
        auto& frame = m_frames[m_frameIndex];
        frame.textureResources.reserve(frame.textureResources.size() + 2);
        frame.textureResources.push_back(source.m_resource);
        frame.textureResources.push_back(texture.m_resource);
        D3D12_RESOURCE_BARRIER barrier{};
        barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        if (source.m_state != D3D12_RESOURCE_STATE_COPY_SOURCE)
        {
            barrier.Transition = {source.m_resource.Get(), D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,
                source.m_state, D3D12_RESOURCE_STATE_COPY_SOURCE};
            frame.commandList->ResourceBarrier(1, &barrier);
            source.m_state = D3D12_RESOURCE_STATE_COPY_SOURCE;
        }
        constexpr auto readState = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE |
            D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
        if (texture.m_uploaded)
        {
            barrier.Transition = {texture.m_resource.Get(), D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,
                readState, D3D12_RESOURCE_STATE_COPY_DEST};
            frame.commandList->ResourceBarrier(1, &barrier);
        }
        D3D12_TEXTURE_COPY_LOCATION src{}, dst{};
        src.pResource = source.m_resource.Get();
        src.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        src.PlacedFootprint.Footprint = {texture.m_resource->GetDesc().Format, sourceX+width,
            sourceY+height, 1, static_cast<UINT>(rowPitch)};
        dst.pResource = texture.m_resource.Get();
        dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        const D3D12_BOX box{sourceX,sourceY,0,sourceX+width,sourceY+height,1};
        frame.commandList->CopyTextureRegion(&dst,destinationX,destinationY,0,&src,&box);
        barrier.Transition = {texture.m_resource.Get(), D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,
            D3D12_RESOURCE_STATE_COPY_DEST, readState};
        frame.commandList->ResourceBarrier(1, &barrier);
        texture.m_uploaded = true;
    }

    namespace
    {
        constexpr auto sampleState = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
        void Transition(ID3D12GraphicsCommandList* cmd, ID3D12Resource* resource,
            D3D12_RESOURCE_STATES from, D3D12_RESOURCE_STATES to)
        {
            D3D12_RESOURCE_BARRIER barrier{};
            barrier.Transition = {resource,D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,from,to};
            cmd->ResourceBarrier(1,&barrier);
        }

        void SetExtent(ID3D12GraphicsCommandList* cmd, UINT width, UINT height)
        {
            D3D12_VIEWPORT viewport{0,0,float(width),float(height),0,1};
            D3D12_RECT scissor{0,0,LONG(width),LONG(height)};
            cmd->RSSetViewports(1,&viewport);
            cmd->RSSetScissorRects(1,&scissor);
        }
    }

    void GraphicsContext::CopyFrame(Texture2D& color,Texture2D& depth)
    {
        if (!m_recording || m_depthPass) throw std::logic_error("CopyFrame requires the main render pass.");
        auto fits = [&](Texture2D& t) {
            return t.m_queue.Get()==m_commandQueue.Get() && t.m_width==m_width && t.m_height==m_height;
        };
        if (!fits(color) || !fits(depth) || color.m_format!=TextureFormat::RGBA8_UNorm || depth.m_format!=TextureFormat::R32_Float)
            throw std::invalid_argument("Frame copy textures must match the current frame.");
        auto& frame=m_frames[m_frameIndex];
        auto cmd=frame.commandList.Get();
        auto copy = [&](Texture2D& dest,ID3D12Resource* src,D3D12_RESOURCE_STATES state) {
            frame.textureResources.push_back(dest.m_resource);
            Transition(cmd,src,state,D3D12_RESOURCE_STATE_COPY_SOURCE);
            if (dest.m_uploaded) Transition(cmd,dest.m_resource.Get(),sampleState,D3D12_RESOURCE_STATE_COPY_DEST);
            cmd->CopyResource(dest.m_resource.Get(),src);
            Transition(cmd,dest.m_resource.Get(),D3D12_RESOURCE_STATE_COPY_DEST,sampleState);
            Transition(cmd,src,D3D12_RESOURCE_STATE_COPY_SOURCE,state);
            dest.m_uploaded=true;
        };
        copy(color,m_renderTargets[m_backBufferIndex].Get(),D3D12_RESOURCE_STATE_RENDER_TARGET);
        copy(depth,frame.depthBuffer.Get(),D3D12_RESOURCE_STATE_DEPTH_WRITE);
    }

    void GraphicsContext::BeginDepthPass(Texture2D& target)
    {
        if (!m_recording || m_depthPass) throw std::logic_error("Cannot begin depth pass.");
        if (!target.m_dsvHeap || target.m_queue.Get()!=m_commandQueue.Get())
            throw std::invalid_argument("Expected a depth texture on this context.");
        auto& frame=m_frames[m_frameIndex];
        auto cmd=frame.commandList.Get();
        frame.textureResources.push_back(target.m_resource);
        Transition(cmd,target.m_resource.Get(),target.m_uploaded?sampleState:D3D12_RESOURCE_STATE_COPY_DEST,
            D3D12_RESOURCE_STATE_DEPTH_WRITE);
        auto handle=target.m_dsvHeap->GetCPUDescriptorHandleForHeapStart();
        cmd->OMSetRenderTargets(0,nullptr,FALSE,&handle);
        cmd->ClearDepthStencilView(handle,D3D12_CLEAR_FLAG_DEPTH,m_depthClearValue,0,0,nullptr);
        SetExtent(cmd,target.m_width,target.m_height);
        m_depthPass=&target;
    }

    void GraphicsContext::EndDepthPass(Texture2D& target)
    {
        if (m_depthPass!=&target) throw std::logic_error("Mismatched depth pass.");
        auto& frame=m_frames[m_frameIndex];
        auto cmd=frame.commandList.Get();
        cmd->OMSetRenderTargets(1,&m_rtvHandles[m_backBufferIndex],FALSE,&frame.dsv);
        Transition(cmd,target.m_resource.Get(),D3D12_RESOURCE_STATE_DEPTH_WRITE,sampleState);
        SetExtent(cmd,m_width,m_height);
        target.m_uploaded=true;
        m_depthPass=nullptr;
    }

    void GraphicsContext::CopyTextureRegion(Texture2D& destination,const Texture2D& source,
        unsigned int destinationX,unsigned int destinationY,unsigned int sourceX,unsigned int sourceY,
        unsigned int width,unsigned int height)
    {
        if (!m_recording) throw std::logic_error("BeginFrame must succeed before copying textures.");
        if (&destination==&source || !source.m_uploaded || destination.m_format!=source.m_format ||
            source.m_queue.Get()!=m_commandQueue.Get() || destination.m_queue.Get()!=m_commandQueue.Get())
            throw std::invalid_argument("Texture copies need distinct compatible resources on this context and an initialized source.");
        if (!width || !height || sourceX>source.m_width || sourceY>source.m_height ||
            destinationX>destination.m_width || destinationY>destination.m_height ||
            width>source.m_width-sourceX || height>source.m_height-sourceY ||
            width>destination.m_width-destinationX || height>destination.m_height-destinationY)
            throw std::out_of_range("Texture copy rectangle exceeds its source or destination.");
        auto& frame=m_frames[m_frameIndex];
        frame.textureResources.reserve(frame.textureResources.size()+2);
        frame.textureResources.push_back(source.m_resource); frame.textureResources.push_back(destination.m_resource);
        constexpr auto readState=D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE|D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
        D3D12_RESOURCE_BARRIER barrier{}; barrier.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barrier.Transition={source.m_resource.Get(),D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,readState,D3D12_RESOURCE_STATE_COPY_SOURCE};
        frame.commandList->ResourceBarrier(1,&barrier);
        if(destination.m_uploaded)
        {
            barrier.Transition={destination.m_resource.Get(),D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,readState,D3D12_RESOURCE_STATE_COPY_DEST};
            frame.commandList->ResourceBarrier(1,&barrier);
        }
        D3D12_TEXTURE_COPY_LOCATION src{},dst{};
        src.pResource=source.m_resource.Get(); src.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        dst.pResource=destination.m_resource.Get(); dst.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        const D3D12_BOX box{sourceX,sourceY,0,sourceX+width,sourceY+height,1};
        frame.commandList->CopyTextureRegion(&dst,destinationX,destinationY,0,&src,&box);
        barrier.Transition={source.m_resource.Get(),D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,D3D12_RESOURCE_STATE_COPY_SOURCE,readState};
        frame.commandList->ResourceBarrier(1,&barrier);
        barrier.Transition={destination.m_resource.Get(),D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,D3D12_RESOURCE_STATE_COPY_DEST,readState};
        frame.commandList->ResourceBarrier(1,&barrier); destination.m_uploaded=true;
    }

    void GraphicsContext::BindTexture(unsigned int rootParameterIndex, const Texture2D& texture)
    {
        if (!m_recording)
            throw std::logic_error("BeginFrame must succeed before binding a texture.");
        if (texture.m_queue.Get() != m_commandQueue.Get())
            throw std::invalid_argument("Texture belongs to another graphics context or initialization.");
        if (!texture.m_uploaded)
            throw std::logic_error("Upload texture pixels before binding them.");
        auto& frame = m_frames[m_frameIndex];
        if (frame.textureDescriptorsUsed >= TextureBindingsPerFrame)
            throw std::overflow_error("Frame texture descriptor capacity exceeded.");
        frame.textureResources.push_back(texture.m_resource);
        const UINT increment = m_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
        auto cpu = frame.textureHeap->GetCPUDescriptorHandleForHeapStart();
        auto gpu = frame.textureHeap->GetGPUDescriptorHandleForHeapStart();
        cpu.ptr += SIZE_T(frame.textureDescriptorsUsed) * increment;
        gpu.ptr += UINT64(frame.textureDescriptorsUsed) * increment;
        m_device->CopyDescriptorsSimple(1, cpu, texture.m_srvHeap->GetCPUDescriptorHandleForHeapStart(),
            D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
        if (m_computeBound) frame.commandList->SetComputeRootDescriptorTable(rootParameterIndex, gpu);
        else frame.commandList->SetGraphicsRootDescriptorTable(rootParameterIndex, gpu);
        ++frame.textureDescriptorsUsed;
    }

    void GraphicsContext::BindTextures(unsigned int rootParameterIndex, std::span<const Texture2D* const> textures)
    {
        if (!m_recording) throw std::logic_error("BeginFrame must succeed before binding textures.");
        auto& frame=m_frames[m_frameIndex];
        if (textures.empty() || textures.size()>TextureBindingsPerFrame-frame.textureDescriptorsUsed)
            throw std::overflow_error("Texture array exceeds frame descriptor capacity.");
        for (const auto* texture:textures)
            if (!texture || texture->m_queue.Get()!=m_commandQueue.Get() || !texture->m_uploaded)
                throw std::invalid_argument("Texture arrays require uploaded textures from this context.");
        const UINT increment=m_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
        auto cpu=frame.textureHeap->GetCPUDescriptorHandleForHeapStart();
        auto gpu=frame.textureHeap->GetGPUDescriptorHandleForHeapStart();
        cpu.ptr+=SIZE_T(frame.textureDescriptorsUsed)*increment;
        gpu.ptr+=UINT64(frame.textureDescriptorsUsed)*increment;
        for (const auto* texture:textures)
        {
            m_device->CopyDescriptorsSimple(1,cpu,texture->m_srvHeap->GetCPUDescriptorHandleForHeapStart(),D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
            frame.textureResources.push_back(texture->m_resource);
            cpu.ptr+=increment;
        }
        if (m_computeBound) frame.commandList->SetComputeRootDescriptorTable(rootParameterIndex,gpu);
        else frame.commandList->SetGraphicsRootDescriptorTable(rootParameterIndex,gpu);
        frame.textureDescriptorsUsed+=UINT(textures.size());
    }

    void GraphicsContext::Draw(unsigned int vertexCount, unsigned int instanceCount)
    {
        if (!m_recording)
            throw std::logic_error("BeginFrame must succeed before drawing.");

        m_frames[m_frameIndex].commandList->DrawInstanced(vertexCount, instanceCount, 0, 0);
    }

    void GraphicsContext::DrawIndirect(GPUBuffer& arguments, size_t byteOffset)
    {
        if (!m_recording || m_computeBound || arguments.m_queue.Get() != m_commandQueue.Get())
            throw std::logic_error("Indirect drawing requires a graphics pipeline on the buffer's owning context.");
        if (byteOffset % 4 || byteOffset > arguments.m_capacity ||
            arguments.m_capacity - byteOffset < sizeof(D3D12_DRAW_ARGUMENTS))
            throw std::invalid_argument("Indirect draw arguments must contain four aligned uint32 values.");
        auto& frame = m_frames[m_frameIndex];
        frame.textureResources.push_back(arguments.m_resource);
        if (arguments.m_state != D3D12_RESOURCE_STATE_INDIRECT_ARGUMENT)
        {
            D3D12_RESOURCE_BARRIER barrier{};
            barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
            barrier.Transition = { arguments.m_resource.Get(), D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,
                arguments.m_state, D3D12_RESOURCE_STATE_INDIRECT_ARGUMENT };
            frame.commandList->ResourceBarrier(1, &barrier);
            arguments.m_state = D3D12_RESOURCE_STATE_INDIRECT_ARGUMENT;
        }
        frame.commandList->ExecuteIndirect(m_drawSignature.Get(), 1, arguments.m_resource.Get(), byteOffset, nullptr, 0);
    }

    void GraphicsContext::BindStorageBuffer(unsigned int rootParameterIndex, GPUBuffer& buffer, BufferAccess access)
    {
        if (!m_recording || buffer.m_queue.Get() != m_commandQueue.Get())
            throw std::logic_error("GPU storage requires an active frame on its owning context.");
        auto& frame = m_frames[m_frameIndex];
        frame.textureResources.push_back(buffer.m_resource);
        const bool write = access == BufferAccess::ReadWrite;
        const auto state = write ? D3D12_RESOURCE_STATE_UNORDERED_ACCESS :
            D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        if (buffer.m_state != state)
        {
            D3D12_RESOURCE_BARRIER barrier{};
            barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
            barrier.Transition = { buffer.m_resource.Get(), D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, buffer.m_state, state };
            frame.commandList->ResourceBarrier(1, &barrier);
            buffer.m_state = state;
        }
        else if (write)
        {
            // A recycled storage buffer may still be in UAV state after an
            // earlier dispatch. Order those writes before its next use.
            D3D12_RESOURCE_BARRIER barrier{};
            barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
            barrier.UAV.pResource = buffer.m_resource.Get();
            frame.commandList->ResourceBarrier(1, &barrier);
        }
        const auto address = buffer.m_resource->GetGPUVirtualAddress();
        if (m_computeBound)
        {
            if (write) frame.commandList->SetComputeRootUnorderedAccessView(rootParameterIndex, address);
            else frame.commandList->SetComputeRootShaderResourceView(rootParameterIndex, address);
        }
        else
        {
            if (write) frame.commandList->SetGraphicsRootUnorderedAccessView(rootParameterIndex, address);
            else frame.commandList->SetGraphicsRootShaderResourceView(rootParameterIndex, address);
        }
    }

    void GraphicsContext::UploadBuffer(GPUBuffer& buffer,const void* data,size_t byteCount,size_t offset)
    {
        if (!m_recording || buffer.m_queue.Get()!=m_commandQueue.Get())
            throw std::logic_error("Buffer upload requires an active frame in the owning context.");
        if (!data || !byteCount || offset>buffer.m_capacity || byteCount>buffer.m_capacity-offset)
            throw std::invalid_argument("Buffer upload exceeds storage capacity.");
        auto upload=std::make_unique<Buffer>(*this,byteCount);
        upload->SetData(data,byteCount);
        auto& frame=m_frames[m_frameIndex];
        if (buffer.m_state!=D3D12_RESOURCE_STATE_COPY_DEST)
        {
            D3D12_RESOURCE_BARRIER barrier{}; barrier.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
            barrier.Transition={buffer.m_resource.Get(),D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,buffer.m_state,D3D12_RESOURCE_STATE_COPY_DEST};
            frame.commandList->ResourceBarrier(1,&barrier); buffer.m_state=D3D12_RESOURCE_STATE_COPY_DEST;
        }
        frame.commandList->CopyBufferRegion(buffer.m_resource.Get(),offset,upload->GetNative(),0,byteCount);
        frame.textureResources.push_back(upload->GetNative()); frame.textureResources.push_back(buffer.m_resource);
    }

    void GraphicsContext::CopyBufferToReadback(ReadbackBuffer& destination,GPUBuffer& source,size_t bytes,
        size_t sourceOffset,size_t destinationOffset)
    {
        auto& target=*destination.m_state;
        if(!m_recording || target.queue.Get()!=m_commandQueue.Get() || source.m_queue.Get()!=m_commandQueue.Get())
            throw std::logic_error("Readback copies require an active frame on the owning context.");
        if(!bytes || sourceOffset>source.m_capacity || bytes>source.m_capacity-sourceOffset ||
            destinationOffset>target.capacity || bytes>target.capacity-destinationOffset)
            throw std::invalid_argument("Readback copy exceeds buffer bounds.");
        if(target.recording || (target.completion && !destination.IsReady()))
            throw std::logic_error("Readback storage is still in flight.");
        auto& frame=m_frames[m_frameIndex];
        if(source.m_state!=D3D12_RESOURCE_STATE_COPY_SOURCE)
        {
            D3D12_RESOURCE_BARRIER barrier{}; barrier.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
            barrier.Transition={source.m_resource.Get(),D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,source.m_state,D3D12_RESOURCE_STATE_COPY_SOURCE};
            frame.commandList->ResourceBarrier(1,&barrier); source.m_state=D3D12_RESOURCE_STATE_COPY_SOURCE;
        }
        frame.commandList->CopyBufferRegion(target.resource.Get(),destinationOffset,source.m_resource.Get(),sourceOffset,bytes);
        target.recording=true; target.completion=0;
        frame.readbacks.push_back(destination.m_state);
        frame.textureResources.push_back(target.resource); frame.textureResources.push_back(source.m_resource);
    }

    void GraphicsContext::Dispatch(unsigned int x, unsigned int y, unsigned int z)
    {
        if (!m_recording || !m_computeBound)
            throw std::logic_error("Bind a compute pipeline during a frame before dispatching.");
        if (!x || !y || !z || x > 65535 || y > 65535 || z > 65535)
            throw std::invalid_argument("Invalid compute dispatch dimensions.");
        m_frames[m_frameIndex].commandList->Dispatch(x, y, z);
    }

    bool GraphicsContext::EndFrame()
    {
        if (m_depthPass) throw std::logic_error("End the depth pass before presenting.");
        if (!m_recording)
            return false;

        if (m_timestampHeap)
        {
            auto* commands=m_frames[m_frameIndex].commandList.Get();
            commands->EndQuery(m_timestampHeap.Get(),D3D12_QUERY_TYPE_TIMESTAMP,m_frameIndex*2+1);
            commands->ResolveQueryData(m_timestampHeap.Get(),D3D12_QUERY_TYPE_TIMESTAMP,m_frameIndex*2,2,m_timestampReadback.Get(),m_frameIndex*16);
        }

        D3D12_RESOURCE_BARRIER barrier = {};
        barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barrier.Transition.pResource = m_renderTargets[m_backBufferIndex].Get();
        barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
        barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PRESENT;
        m_frames[m_frameIndex].commandList->ResourceBarrier(1, &barrier);

        m_recording = false;
        if (FAILED(m_frames[m_frameIndex].commandList->Close()))
        {
            m_initialized = false;
            return false;
        }

        ID3D12CommandList* lists[] = { m_frames[m_frameIndex].commandList.Get() };
        m_commandQueue->ExecuteCommandLists(1, lists);

        // Tag this slot's resources; BeginFrame will wait before reusing them.
        const UINT64 submittedValue = ++m_fenceValue;
        if (FAILED(m_commandQueue->Signal(m_fence.Get(), submittedValue)))
        {
            m_initialized = false;
            return false;
        }
        m_frames[m_frameIndex].fenceValue = submittedValue;
        for(auto& state:m_frames[m_frameIndex].readbacks) {state->completion=submittedValue;state->recording=false;}
        m_frames[m_frameIndex].readbacks.clear();

        // Automatic exclusive fullscreen is disabled when the swap chain is
        // created, so the tearing flag is valid for this windowed flip chain.
        const UINT presentFlags=!m_vsyncEnabled && m_tearingSupported ? DXGI_PRESENT_ALLOW_TEARING : 0;
        if (FAILED(m_swapChain->Present(m_vsyncEnabled ? 1 : 0, presentFlags)))
        {
            m_initialized = false;
            return false;
        }
        m_frameIndex = (m_frameIndex + 1) % FramesInFlight;

        return true;
    }

    UINT GraphicsContext::GetWidth() const { return m_width; }
    UINT GraphicsContext::GetHeight() const { return m_height; }
    UINT GraphicsContext::GetFrameIndex() const
    {
        if (!m_recording)
            throw std::logic_error("BeginFrame must succeed before accessing the frame slot.");
        return m_frameIndex;
    }
    uint64_t GraphicsContext::GetFrameSequence() const
    {
        if (!m_recording) throw std::logic_error("BeginFrame must succeed before accessing the frame sequence.");
        return m_frameSequence;
    }
    ID3D12Device* GraphicsContext::GetDevice() const { return m_device.Get(); }

    ID3D12GraphicsCommandList* GraphicsContext::GetCommandList() const
    {
        if (!m_recording)
            throw std::logic_error("BeginFrame must succeed before binding a pipeline.");
        return m_frames[m_frameIndex].commandList.Get();
    }

    bool GraphicsContext::WaitForGPU()
    {
        if (!m_commandQueue || !m_fence || !m_fenceEvent)
            return false;

        // Advance to a new fence checkpoint.
        const UINT64 waitValue = ++m_fenceValue;

        HRESULT hr = m_commandQueue->Signal(m_fence.Get(), waitValue);

        if (FAILED(hr))
            return false;

        return WaitForFence(waitValue);
    }

    bool GraphicsContext::WaitForFence(UINT64 waitValue)
    {
        if (!m_fence || !m_fenceEvent)
            return false;

        // Check whether the GPU already reached this slot's checkpoint.
        UINT64 completedValue = m_fence->GetCompletedValue();

        // UINT64_MAX indicates device removal.
        if (completedValue == UINT64_MAX)
            return false;

        if (completedValue < waitValue)
        {
            // Request event notification.
            HRESULT hr = m_fence->SetEventOnCompletion(waitValue, m_fenceEvent);

            if (FAILED(hr))
                return false;

            // Wait until the event is signaled.
            DWORD result = WaitForSingleObject(m_fenceEvent, INFINITE);

            if (result != WAIT_OBJECT_0)
                return false;
            // The fence is also signaled on device removal.
            completedValue = m_fence->GetCompletedValue();
            if (completedValue == UINT64_MAX || completedValue < waitValue)
                return false;
        }

        return true;
    }

    GraphicsContext::~GraphicsContext()
    {
        Shutdown();
    }

    void GraphicsContext::Shutdown()
    {
        m_depthPass=nullptr;
        m_initialized = false;
        m_recording = false;
        m_frameIndex = 0;
        m_backBufferIndex = 0;
        // Finish queued GPU work before releasing resources.
        if (m_commandQueue && m_fence && m_fenceEvent)
        {
            if (!WaitForGPU())
            {
                OutputDebugStringW(L"Warning: GPU synchronization failed during shutdown.\n");
            }
        }

        for (auto& frame : m_frames)
        {
            frame.commandList.Reset();
            for(auto& state:frame.readbacks) state->recording=false;
            frame.readbacks.clear();
            frame.allocator.Reset();
            frame.depthBuffer.Reset();
            frame.textureResources.clear();
            frame.textureHeap.Reset();
            frame.textureDescriptorsUsed = 0;
            frame.dsv = {};
            frame.fenceValue = 0;
        }

        if (m_fenceEvent)
        {
            CloseHandle(m_fenceEvent);
            m_fenceEvent = nullptr;
        }

        m_fence.Reset();
        m_timestampHeap.Reset(); m_timestampReadback.Reset(); m_timestampFrequency=0;
        m_fenceValue = 0;
        m_frameSequence = 0;

        for (auto& target : m_renderTargets)
			target.Reset();

		m_rtvHeap.Reset();
        m_dsvHeap.Reset();
		m_swapChain.Reset();
        m_tearingSupported = false;

        m_drawSignature.Reset();
		m_commandQueue.Reset();
        m_device.Reset();
        m_adapter.Reset();
        m_factory.Reset();

        m_width = 0;
		m_height = 0;
        m_hwnd = nullptr;
    }
}
