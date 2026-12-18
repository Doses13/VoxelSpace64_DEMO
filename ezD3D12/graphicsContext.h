#pragma once

#include <Windows.h>
#include <dxgi1_6.h>
#include <wrl/client.h>
#include <d3d12.h>
#include <array>
#include <cstddef>
#include <vector>
#include <span>
#include <optional>
#include <cstdint>
#include <memory>

namespace ezD3D12
{
    class Buffer;
    class Texture2D;
    class GPUBuffer;
    class ReadbackBuffer;
    struct ReadbackState;
    enum class BufferAccess;

    class GraphicsContext
    {
    public:
		GraphicsContext() = default;
        GraphicsContext(const GraphicsContext&) = delete;
        GraphicsContext& operator=(const GraphicsContext&) = delete;

        bool Initialize(HWND hwnd);
        void Shutdown();

        bool BeginFrame(const std::array<float, 4>& clearColor);
        void ResizeToClient();

        void BindVertexBuffer(
            const Buffer& buffer,
            size_t stride,
            size_t vertexCount,
            unsigned int inputSlot = 0,
            size_t offset = 0
        );

        void BindConstantBuffer(
            unsigned int rootParameterIndex,
            const Buffer& buffer,
            size_t offset = 0
        );

        void Draw(unsigned int vertexCount, unsigned int instanceCount = 1);
        // GPU-written vertex count, instance count, first vertex, first instance.
        void DrawIndirect(GPUBuffer& arguments, size_t byteOffset = 0);

        // Record a whole-texture copy during an active frame. Source pixels can be
        // freed immediately afterward. A zero row pitch means tightly packed rows.
        void UploadTexture(Texture2D& texture, const void* pixels,
            size_t byteCount, size_t sourceRowPitch = 0);
        // GPU storage -> sampleable texture, without CPU readback. Rows in source
        // must be padded to a 256-byte pitch; copies all texels from byte offset 0.
        void CopyBufferToTexture(Texture2D& texture, GPUBuffer& source, size_t rowPitch);
        // Rectangular GPU copies; regions are in texels, buffer pitch in bytes.
        void CopyBufferToTextureRegion(Texture2D& texture, GPUBuffer& source, size_t rowPitch,
            unsigned int destinationX, unsigned int destinationY, unsigned int width, unsigned int height,
            unsigned int sourceX=0, unsigned int sourceY=0);
        void CopyTextureRegion(Texture2D& destination, const Texture2D& source,
            unsigned int destinationX, unsigned int destinationY, unsigned int sourceX, unsigned int sourceY,
            unsigned int width, unsigned int height);
        // Copy the current frame into matching RGBA8 / R32 float textures for a composite.
        void CopyFrame(Texture2D& color, Texture2D& depth);
        void BeginDepthPass(Texture2D& target);
        void EndDepthPass(Texture2D& target);
        // Bind to one texture-table root parameter, after Pipeline::Bind.
        // Resources remain alive until this frame's GPU work has completed.
        void BindTexture(unsigned int rootParameterIndex, const Texture2D& texture);
        // One contiguous SRV table; TextureBinding::count must match its length.
        void BindTextures(unsigned int rootParameterIndex, std::span<const Texture2D* const> textures);
        // Binds a root SRV/UAV to the currently bound graphics or compute pipeline.
        void BindStorageBuffer(unsigned int rootParameterIndex, GPUBuffer& buffer, BufferAccess access);
        // During a frame: copy CPU data into DEFAULT storage. Does not wait.
        void UploadBuffer(GPUBuffer& buffer, const void* data, size_t byteCount, size_t offset=0);
        // Record a copy; ReadbackBuffer becomes readable after this frame's fence.
        void CopyBufferToReadback(ReadbackBuffer& destination,GPUBuffer& source,size_t bytes,
            size_t sourceOffset=0,size_t destinationOffset=0);
        void Dispatch(unsigned int x, unsigned int y = 1, unsigned int z = 1);

        bool EndFrame();
        // Can be changed before initialization or between frames. Defaults to on.
        void SetVSync(bool enabled) { m_vsyncEnabled = enabled; }
        // Configure before Initialize: 1 for conventional depth, 0 for reverse-Z.
        void SetDepthClearValue(float depth);
        // Opt-in timestamps for recorded frame commands, excluding Present.
        // Configure before Initialize. The getter never waits for GPU work.
        void EnableGPUTiming(bool enabled);
        std::optional<double> GetLastGPUTimeMilliseconds() const;

        static constexpr UINT FramesInFlight = 2;
        static constexpr UINT TextureBindingsPerFrame = 4096;
        // Valid after BeginFrame succeeds and until EndFrame submits this frame.
        UINT GetFrameIndex() const;
        uint64_t GetFrameSequence() const;

        UINT GetWidth() const;
        UINT GetHeight() const;

        ~GraphicsContext();

    private:
        friend class Buffer;
        friend class RootSignature;
        friend class Pipeline;
        friend class Texture2D;
        friend class GPUBuffer;
        friend class ReadbackBuffer;
        friend class ComputePipeline;

        ID3D12Device* GetDevice() const;
        ID3D12GraphicsCommandList* GetCommandList() const;

        bool m_initialized = false;
        bool m_recording = false;
        bool m_computeBound = false;
        Texture2D* m_depthPass = nullptr;
        bool m_vsyncEnabled = true;
        bool m_tearingSupported = false;
        float m_depthClearValue = 1.0f;
        bool m_gpuTimingEnabled = false;
        UINT64 m_timestampFrequency = 0;
        Microsoft::WRL::ComPtr<ID3D12QueryHeap> m_timestampHeap;
        Microsoft::WRL::ComPtr<ID3D12Resource> m_timestampReadback;
        UINT m_frameIndex = 0;
        uint64_t m_frameSequence = 0;
        UINT m_backBufferIndex = 0;

        HWND m_hwnd = nullptr;

        bool WaitForGPU();
        bool WaitForFence(UINT64 value);

        bool CreateSwapChainAndRTVs();
        bool CreateRenderTargets();
        bool CreateDepthBuffers();
        bool CreateFrameResources();

        Microsoft::WRL::ComPtr<IDXGIFactory6> m_factory;
        Microsoft::WRL::ComPtr<IDXGIAdapter1> m_adapter;
		Microsoft::WRL::ComPtr<ID3D12Device> m_device;
        Microsoft::WRL::ComPtr<ID3D12CommandSignature> m_drawSignature;
        Microsoft::WRL::ComPtr<ID3D12CommandQueue> m_commandQueue;
        Microsoft::WRL::ComPtr<IDXGISwapChain3> m_swapChain;
        Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> m_rtvHeap;
        Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> m_dsvHeap;
        Microsoft::WRL::ComPtr<ID3D12Fence> m_fence;

        struct FrameResources
        {
            Microsoft::WRL::ComPtr<ID3D12CommandAllocator> allocator;
            Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> commandList;
            Microsoft::WRL::ComPtr<ID3D12Resource> depthBuffer;
            Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> textureHeap;
            std::vector<Microsoft::WRL::ComPtr<ID3D12Resource>> textureResources;
            std::vector<std::shared_ptr<ReadbackState>> readbacks;
            UINT textureDescriptorsUsed = 0;
            D3D12_CPU_DESCRIPTOR_HANDLE dsv{};
            UINT64 fenceValue = 0;
        };
        std::array<FrameResources, FramesInFlight> m_frames;

        static constexpr UINT BufferCount = 2;
        static constexpr DXGI_FORMAT DepthFormat = DXGI_FORMAT_D32_FLOAT;

        std::array<Microsoft::WRL::ComPtr<ID3D12Resource>, BufferCount> m_renderTargets;

        std::array<D3D12_CPU_DESCRIPTOR_HANDLE, BufferCount> m_rtvHandles{};

        UINT m_width = 0;
        UINT m_height = 0;

        UINT64 m_fenceValue = 0;
        HANDLE m_fenceEvent = nullptr;

    };
}
