#include "pch.h"
#include "terrainHeightCache.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <array>

namespace
{
    VS64::ChunkCoordinate Coordinate(double x,double z)
    {
        const double a=std::floor(x/VS64::ChunkSize),b=std::floor(z/VS64::ChunkSize);
        if(!std::isfinite(a) || !std::isfinite(b) || a < -9223372036854775808.0 || a >= 9223372036854775808.0 ||
            b < -9223372036854775808.0 || b >= 9223372036854775808.0)
            throw std::out_of_range("Base map coordinate exceeds the chunk address range.");
        return {int64_t(a),int64_t(b)};
    }
}
VS64::BaseHeightMap::BaseHeightMap(ChunkCoordinate chunk,uint64_t revision,std::vector<float> samples,uint64_t version)
    :m_chunk(chunk),m_revision(revision),m_version(version),m_samples(std::move(samples))
{
    if(m_samples.size()!=SampleCount) throw std::invalid_argument("Base maps need 1024x1024 samples plus an interpolation border.");
}
std::span<const float> VS64::BaseHeightMap::getRow(uint32_t z) const
{
    if(z>=Resolution) throw std::out_of_range("Base map row is out of bounds.");
    return {m_samples.data()+size_t(z)*Stride,Resolution};
}
VS64::BaseHeightSample VS64::BaseHeightMap::sample(double x,double z) const
{
    if(!std::isfinite(x) || !std::isfinite(z) || x<0 || z<0 || x>Resolution || z>Resolution)
        throw std::out_of_range("Base map local coordinate is out of bounds.");
    const auto ix=uint32_t(std::min(std::floor(x),double(Resolution-1)));
    const auto iz=uint32_t(std::min(std::floor(z),double(Resolution-1)));
    const double tx=x-ix,tz=z-iz;
    const size_t at=size_t(iz)*Stride+ix;
    const double a=m_samples[at],b=m_samples[at+1],c=m_samples[at+Stride],d=m_samples[at+Stride+1];
    return {float((a+(b-a)*tx)*(1-tz)+(c+(d-c)*tx)*tz),
        {float((b-a)*(1-tz)+(d-c)*tz),float((c-a)*(1-tx)+(d-b)*tx)}};
}
VS64::TerrainHeightCache::Entry* VS64::TerrainHeightCache::find(ChunkCoordinate chunk)
{
    auto it=std::find_if(m_entries.begin(),m_entries.end(),[&](const Entry& e){return e.chunk==chunk;});
    return it==m_entries.end()?nullptr:&*it;
}
const VS64::TerrainHeightCache::Entry* VS64::TerrainHeightCache::find(ChunkCoordinate chunk) const
{
    auto it=std::find_if(m_entries.begin(),m_entries.end(),[&](const Entry& e){return e.chunk==chunk;});
    return it==m_entries.end()?nullptr:&*it;
}
bool VS64::TerrainHeightCache::fresh(const Entry& e) const {return e.map && e.map->getRevision()==m_revision && e.token==0;}
void VS64::TerrainHeightCache::setMaxMaps(size_t count)
{
    if(!count || count>64) throw std::invalid_argument("Base map cache capacity must be 1..64 maps.");
    m_capacity=count;
    while(m_entries.size()>m_capacity)
        m_entries.erase(std::min_element(m_entries.begin(),m_entries.end(),[](const Entry& a,const Entry& b){return a.lastUse<b.lastUse;}));
}
bool VS64::TerrainHeightCache::request(ChunkCoordinate chunk,int priority)
{
    if(auto* e=find(chunk)) {e->lastUse=++m_clock;e->priority=std::min(e->priority,priority);return true;}
    if(m_entries.size()>=m_capacity)
    {
        auto oldest=m_entries.end();
        for(auto it=m_entries.begin();it!=m_entries.end();++it)
        {
            if(priority>0 && it->priority==0 && !fresh(*it) && !it->failed) continue;
            if(oldest==m_entries.end() || it->lastUse<oldest->lastUse) oldest=it;
        }
        if(oldest==m_entries.end()) return false;
        m_entries.erase(oldest);
    }
    m_entries.push_back({chunk,{},m_nextToken++,++m_clock,priority,false}); return true;
}
bool VS64::TerrainHeightCache::requestChunk(ChunkCoordinate chunk) {return request(chunk,0);}
void VS64::TerrainHeightCache::requestAround(double x,double z)
{
    const auto center=Coordinate(x,z);
    std::array<std::pair<ChunkCoordinate,int>,9> nearby;size_t count=0;
    for(int dz=-1;dz<=1;++dz) for(int dx=-1;dx<=1;++dx)
    {
        if((dx<0 && center.x==INT64_MIN)||(dx>0 && center.x==INT64_MAX)||
            (dz<0 && center.z==INT64_MIN)||(dz>0 && center.z==INT64_MAX)) continue;
        nearby[count++]={{center.x+dx,center.z+dz},1+std::abs(dx)+std::abs(dz)};
    }
    std::sort(nearby.begin(),nearby.begin()+count,[](const auto& a,const auto& b){return a.second<b.second;});
    const std::span wanted(nearby.data(),std::min(count,m_capacity));
    // Protect the overlap before adding new chunks, so an LRU eviction does
    // not throw away a map that is still inside the new neighborhood.
    for(const auto& [chunk,priority]:wanted) if(auto* e=find(chunk)) e->lastUse=++m_clock;
    for(const auto& [chunk,priority]:wanted) request(chunk,priority);
}
std::shared_ptr<const VS64::BaseHeightMap> VS64::TerrainHeightCache::getMap(ChunkCoordinate chunk,bool allowStale)
{
    if(auto* e=find(chunk)) {e->lastUse=++m_clock;if(fresh(*e)||allowStale)return e->map;}
    return {};
}
std::optional<VS64::BaseHeightSample> VS64::TerrainHeightCache::sample(double x,double z)
{
    const auto chunk=Coordinate(x,z); auto map=getMap(chunk);
    if(!map) {requestChunk(chunk);return {};}
    return map->sample(x-double(chunk.x)*ChunkSize,z-double(chunk.z)*ChunkSize);
}
VS64::TerrainHeightCache::State VS64::TerrainHeightCache::getState(ChunkCoordinate chunk) const
{
    const auto* e=find(chunk); if(!e)return State::Missing;
    if(fresh(*e))return State::Fresh;
    if(e->failed)return State::Unavailable;
    if(e->pending)return State::Pending;
    return e->map?State::Stale:State::Queued;
}
VS64::TerrainHeightCache::Statistics VS64::TerrainHeightCache::getStatistics() const
{
    Statistics s{};s.capacity=m_capacity;s.maps=m_entries.size();
    for(const auto& e:m_entries) {s.fresh+=fresh(e);s.pending+=e.pending;if(e.map)s.bytes+=e.map->getByteSize();} return s;
}
bool VS64::TerrainHeightCache::isCurrent(const BaseHeightMap& map) const
{
    const auto* e=find(map.getChunk());
    return e && fresh(*e) && map.getRevision()==m_revision && e->map->getVersion()==map.getVersion();
}
void VS64::TerrainHeightCache::invalidateAll()
{
    for(auto& e:m_entries) {e.token=m_nextToken++;e.pending=false;e.failed=false;}
}
void VS64::TerrainHeightCache::invalidateChunk(ChunkCoordinate chunk)
{
    for(auto& e:m_entries)
    {
        const auto dx=e.chunk.x>=chunk.x?uint64_t(e.chunk.x)-uint64_t(chunk.x):uint64_t(chunk.x)-uint64_t(e.chunk.x);
        const auto dz=e.chunk.z>=chunk.z?uint64_t(e.chunk.z)-uint64_t(chunk.z):uint64_t(chunk.z)-uint64_t(e.chunk.z);
        if(dx<=1 && dz<=1) {e.token=m_nextToken++;e.pending=false;e.failed=false;}
    }
}
void VS64::TerrainHeightCache::setSourceRevision(uint64_t revision)
{
    if(m_revision!=revision) {m_revision=revision;invalidateAll();}
}
std::optional<VS64::TerrainHeightCache::Request> VS64::TerrainHeightCache::acquire()
{
    Entry* selected=nullptr;
    for(auto& e:m_entries) if(!fresh(e) && !e.pending && !e.failed && (!selected || e.priority<selected->priority ||
        (e.priority==selected->priority && e.lastUse<selected->lastUse))) selected=&e;
    if(!selected)return {};
    if(!selected->token)selected->token=m_nextToken++;
    selected->pending=true; return Request{selected->chunk,m_revision,selected->token};
}
bool VS64::TerrainHeightCache::current(const Request& r) const
{
    const auto* e=find(r.chunk);return e && e->token==r.token && r.revision==m_revision;
}
void VS64::TerrainHeightCache::complete(const Request& r,std::shared_ptr<const BaseHeightMap> map)
{
    if(!current(r))return;
    if(!map || map->getChunk()!=r.chunk || map->getRevision()!=r.revision || map->getVersion()!=r.token)
        throw std::invalid_argument("Published base map does not match its request.");
    auto* e=find(r.chunk);e->map=std::move(map);e->token=0;e->pending=false;e->priority=1;e->lastUse=++m_clock;
}
void VS64::TerrainHeightCache::cancel(const Request& r)
{
    if(current(r))find(r.chunk)->pending=false;
}
void VS64::TerrainHeightCache::fail(const Request& r)
{
    if(current(r)) {auto* e=find(r.chunk);e->pending=false;e->failed=true;}
}
