#pragma once
#include "worldPosition.h"
#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace VS64
{
    struct BaseHeightSample
    {
        float height=0;
        DirectX::XMFLOAT2 gradient{}; // Rise/run in terrain-local X/Z.
    };
    class BaseHeightMap
    {
    public:
        static constexpr uint32_t Resolution=1024,Stride=Resolution+1;
        static constexpr size_t SampleCount=size_t(Stride)*Stride;
        BaseHeightMap(ChunkCoordinate chunk,uint64_t revision,std::vector<float> samples,uint64_t version=0);
        ChunkCoordinate getChunk() const {return m_chunk;}
        uint64_t getRevision() const {return m_revision;}
        uint64_t getVersion() const {return m_version;}
        // 1024 owned samples per row; the last row/column is an interpolation border.
        std::span<const float> getRow(uint32_t z) const;
        BaseHeightSample sample(double localX,double localZ) const;
        size_t getByteSize() const {return m_samples.size()*sizeof(float);}
    private:
        ChunkCoordinate m_chunk;
        uint64_t m_revision;
        uint64_t m_version;
        std::vector<float> m_samples;
    };

    // Main-thread CPU cache. Requests are asynchronous; fresh queries never
    // wait, evaluate noise on the CPU, or silently return invalidated maps.
    class TerrainHeightCache
    {
    public:
        enum class State {Missing,Queued,Pending,Fresh,Stale,Unavailable};
        struct Statistics {size_t maps=0,fresh=0,pending=0,bytes=0,capacity=0;};
        void setMaxMaps(size_t count);
        size_t getMaxMaps() const {return m_capacity;}
        bool requestChunk(ChunkCoordinate chunk);
        void requestAround(double x,double z);
        std::shared_ptr<const BaseHeightMap> getMap(ChunkCoordinate chunk,bool allowStale=false);
        std::optional<BaseHeightSample> sample(double x,double z);
        State getState(ChunkCoordinate chunk) const;
        bool isCurrent(const BaseHeightMap& map) const;
        Statistics getStatistics() const;
        void invalidateAll();
        // Also invalidates existing neighboring interpolation borders.
        void invalidateChunk(ChunkCoordinate chunk);
        void setSourceRevision(uint64_t revision);
        // Producer side, also usable by future map/edit providers. Tokens make
        // publication conditional on the request still being current.
        struct Request {ChunkCoordinate chunk; uint64_t revision=0,token=0;};
        std::optional<Request> acquire();
        bool current(const Request& request) const;
        void complete(const Request& request,std::shared_ptr<const BaseHeightMap> map);
        void cancel(const Request& request);
        void fail(const Request& request);
    private:
        friend class Renderer;
        struct Entry
        {
            ChunkCoordinate chunk;
            std::shared_ptr<const BaseHeightMap> map;
            uint64_t token=0,lastUse=0;
            int priority=3;
            bool pending=false;
            bool failed=false;
        };
        std::vector<Entry> m_entries;
        size_t m_capacity=9;
        uint64_t m_revision=1,m_clock=0,m_nextToken=1;
        Entry* find(ChunkCoordinate chunk);
        const Entry* find(ChunkCoordinate chunk) const;
        bool fresh(const Entry& entry) const;
        bool request(ChunkCoordinate chunk,int priority);
    };
}
