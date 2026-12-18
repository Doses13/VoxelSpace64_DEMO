#include "pch.h"
#include "renderer.h"
#include "scene.h"
#include "voxelTerrain.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace
{
    struct TerrainConstants
    {
        DirectX::XMFLOAT4X4 wvp, world;
        DirectX::XMFLOAT3 origin; float inner;
        DirectX::XMFLOAT2 viewport; float splat, outer;
        DirectX::XMFLOAT2 gridOrigin; float step, horizontalScale;
        DirectX::XMUINT2 mapSize, gridSize;
        DirectX::XMUINT2 baseMapSize; float baseStep; UINT tileSize;
        UINT columns, detailEnabled; float detailHeightScale; UINT tiled;
        UINT blockWidth, packedColumns, fullWidth, blockPadding;
        DirectX::XMFLOAT2 sourceOrigin; float sourceSpacing; UINT generated;
    };
    static_assert(sizeof(TerrainConstants) == 256);
    struct SourceLevel
    {
        UINT width=0,height=0;
        std::vector<float> heights;
        std::vector<UINT32> colors;
    };
    // Camera-independent vertical reach per map-coordinate unit. Max-filtering
    // nearby gradients also covers interpolation between the source texels.
    std::vector<float> LengthMap(const float* heights,UINT width,UINT height,float step,bool wrap=false)
    {
        std::vector<float> slopes(size_t(width)*height), result(slopes.size());
        auto index=[&](int value,UINT size){return wrap?UINT((value+int(size))%int(size)):UINT(std::clamp(value,0,int(size)-1));};
        for (UINT z=0;z<height;++z) for (UINT x=0;x<width;++x)
        {
            const float h=heights[size_t(z)*width+x];
            const float dx=std::max(std::abs(h-heights[size_t(z)*width+index(int(x)-1,width)]),
                std::abs(h-heights[size_t(z)*width+index(int(x)+1,width)]));
            const float dz=std::max(std::abs(h-heights[size_t(index(int(z)-1,height))*width+x]),
                std::abs(h-heights[size_t(index(int(z)+1,height))*width+x]));
            slopes[size_t(z)*width+x]=(dx+dz)/step;
        }
        for (UINT z=0;z<height;++z) for (UINT x=0;x<width;++x)
        {
            float value=0;
            for (int dz=-1;dz<=1;++dz) for (int dx=-1;dx<=1;++dx)
                value=std::max(value,slopes[size_t(index(int(z)+dz,height))*width+index(int(x)+dx,width)]);
            result[size_t(z)*width+x]=value;
        }
        return result;
    }
    UINT32 AverageColor(const std::array<UINT32, 4>& colors)
    {
        UINT32 result = 0;
        for (UINT shift = 0; shift < 32; shift += 8)
        {
            UINT sum = 2;
            for (auto c : colors) sum += (c >> shift) & 255;
            result |= (sum / 4) << shift;
        }
        return result;
    }
    struct Box { double lo[3], hi[3]; };
    // Test the same center planes as the VS. There is deliberately no upper
    // screen plane: an above-screen center may stretch down into the viewport.
    struct CenterFrustum
    {
        std::array<DirectX::XMFLOAT4,6> planes;
        CenterFrustum(DirectX::FXMMATRIX wvp, float marginX, float marginY)
        {
            const auto columns=DirectX::XMMatrixTranspose(wvp);
            const auto x=columns.r[0], y=columns.r[1], z=columns.r[2], w=columns.r[3];
            DirectX::XMStoreFloat4(&planes[0],DirectX::XMVectorMultiplyAdd(w,DirectX::XMVectorReplicate(marginX),x));
            DirectX::XMStoreFloat4(&planes[1],DirectX::XMVectorMultiplyAdd(w,DirectX::XMVectorReplicate(marginX),DirectX::XMVectorNegate(x)));
            DirectX::XMStoreFloat4(&planes[2],DirectX::XMVectorMultiplyAdd(w,DirectX::XMVectorReplicate(marginY),y));
            DirectX::XMStoreFloat4(&planes[3],z);
            DirectX::XMStoreFloat4(&planes[4],DirectX::XMVectorSubtract(w,z));
            DirectX::XMStoreFloat4(&planes[5],w);
        }
        // -1: outside, 0: intersects, 1: wholly inside.
        int Classify(double x0,double z0,double x1,double z1,DirectX::XMFLOAT2 heights) const
        {
            const double center[3]{(x0+x1)*.5,(heights.x+heights.y)*.5,(z0+z1)*.5};
            const double extent[3]{(x1-x0)*.5,(heights.y-heights.x)*.5,(z1-z0)*.5};
            bool inside=true;
            for (auto p:planes)
            {
                const double distance=p.x*center[0]+p.y*center[1]+p.z*center[2]+p.w;
                const double radius=std::abs(p.x)*extent[0]+std::abs(p.y)*extent[1]+std::abs(p.z)*extent[2];
                const double epsilon=1.e-4*(1+std::abs(distance)+radius+std::abs(double(p.w)));
                if (distance+radius < -epsilon) return -1;
                inside &= distance-radius > epsilon;
            }
            return inside?1:0;
        }
    };
    Box WorldBox(float x0, float z0, float x1, float z1, float h0, float h1, DirectX::FXMMATRIX world)
    {
        Box b{{INFINITY, INFINITY, INFINITY}, {-INFINITY, -INFINITY, -INFINITY}};
        for (int i = 0; i < 8; ++i)
        {
            DirectX::XMFLOAT3 p;
            DirectX::XMStoreFloat3(&p, DirectX::XMVector3TransformCoord(
                DirectX::XMVectorSet(i&1 ? x1:x0, i&2 ? h1:h0, i&4 ? z1:z0, 1), world));
            const double v[3]{p.x,p.y,p.z};
            for (int a=0;a<3;++a) { b.lo[a]=std::min(b.lo[a],v[a]); b.hi[a]=std::max(b.hi[a],v[a]); }
        }
        // Leave room for CPU/GPU floating-point differences at shell boundaries.
        for (int a=0;a<3;++a)
        {
            const double epsilon=1.e-5*(1+std::max(std::abs(b.lo[a]),std::abs(b.hi[a])));
            b.lo[a]-=epsilon; b.hi[a]+=epsilon;
        }
        return b;
    }
    std::pair<double,double> Distances(const Box& b, const DirectX::XMFLOAT3& origin)
    {
        const double o[3]{origin.x,origin.y,origin.z};
        double nearest=0, farthest=0;
        for (int a=0;a<3;++a)
        {
            const double n=std::max({b.lo[a]-o[a],0.0,o[a]-b.hi[a]});
            const double f=std::max(std::abs(b.lo[a]-o[a]),std::abs(b.hi[a]-o[a]));
            nearest+=n*n; farthest+=f*f;
        }
        return {nearest,farthest};
    }

    struct Point { double x,z; };
    struct ViewWedge { Point apex, first, last; bool bounded=false; };
    ViewWedge MakeViewWedge(DirectX::FXMMATRIX inverseWVP, const DirectX::XMFLOAT3& camera,
        double horizontal,float marginX,float marginY)
    {
        ViewWedge wedge{{camera.x/horizontal,camera.z/horizontal},{},{},false};
        std::vector<double> angles;
        for (int i=0;i<3;++i)
        {
            // Centers may be above the screen because their bottoms extend
            // down into it. Include the unbounded upward view direction too.
            auto v=DirectX::XMVector4Transform(i==2?DirectX::XMVectorSet(0,1,0,0):
                DirectX::XMVectorSet(i?marginX:-marginX,-marginY,0,1),inverseWVP); // Reverse-Z far plane.
            DirectX::XMFLOAT4 p; DirectX::XMStoreFloat4(&p,v);
            const double dx=i==2?p.x:double(p.x)/p.w-camera.x;
            const double dz=i==2?p.z:double(p.z)/p.w-camera.z;
            if (!std::isfinite(dx) || !std::isfinite(dz)) return wedge;
            if (dx*dx+dz*dz>1.e-16) angles.push_back(std::atan2(dz,dx));
        }
        if (angles.size()<2) return wedge;
        std::sort(angles.begin(),angles.end());
        double gap=0; size_t after=0;
        constexpr double circle=6.283185307179586;
        for (size_t i=0;i<angles.size();++i)
        {
            const double next=i+1<angles.size()?angles[i+1]:angles[0]+circle;
            if (next-angles[i]>gap) { gap=next-angles[i]; after=(i+1)%angles.size(); }
        }
        if (gap<=circle/2+1.e-6) return wedge; // Projection covers a full plane.
        const double start=angles[after]-1.e-5, end=start+(circle-gap)+2.e-5;
        wedge.first={std::cos(start),std::sin(start)};
        wedge.last={std::cos(end),std::sin(end)};
        wedge.bounded=true;
        return wedge;
    }
    bool ClipToView(const ViewWedge& wedge,double& x0,double& z0,double& x1,double& z1,double footprint=0)
    {
        if (x0>x1 || z0>z1) return false;
        if (!wedge.bounded) return true;
        std::vector<Point> polygon{{x0,z0},{x1,z0},{x1,z1},{x0,z1}};
        for (int side=0;side<2;++side)
        {
            const Point d=side?wedge.last:wedge.first;
            auto distance=[&](Point p){return (side?-1:1)*(d.x*(p.z-wedge.apex.z)-d.z*(p.x-wedge.apex.x))
                +footprint*(std::abs(d.x)+std::abs(d.z));};
            std::vector<Point> clipped;
            Point a=polygon.back(); double da=distance(a);
            for (Point b:polygon)
            {
                const double db=distance(b);
                if ((da>=0)!=(db>=0))
                {
                    const double t=da/(da-db);
                    clipped.push_back({std::lerp(a.x,b.x,t),std::lerp(a.z,b.z,t)});
                }
                if (db>=0) clipped.push_back(b);
                a=b; da=db;
            }
            if (clipped.empty()) return false;
            polygon=std::move(clipped);
        }
        x0=z0=INFINITY; x1=z1=-INFINITY;
        for (Point p:polygon) { x0=std::min(x0,p.x); x1=std::max(x1,p.x); z0=std::min(z0,p.z); z1=std::max(z1,p.z); }
        return true;
    }

    float CappedSplatStep(float requested,double sourceSpacing)
    {
        // At most two centers per source texel axis. Keep every band on a
        // stationary power-of-two lattice, including non-power-of-two sources.
        return std::max(requested,float(std::exp2(std::ceil(std::log2(sourceSpacing*.5)))));
    }

}

void VS64::Renderer::HeightBounds::Build(const std::vector<float>& heights,UINT width,UINT height)
{
    levels.clear();
    Level leaf; leaf.width=width; leaf.height=height; leaf.ranges.reserve(heights.size());
    for (float h:heights) leaf.ranges.push_back({h,h});
    levels.push_back(std::move(leaf));
    while (width>1 || height>1)
    {
        const auto& parent=levels.back();
        Level next; next.width=(width+1)/2; next.height=(height+1)/2;
        next.ranges.resize(size_t(next.width)*next.height);
        for (UINT z=0;z<next.height;++z) for (UINT x=0;x<next.width;++x)
        {
            DirectX::XMFLOAT2 range{INFINITY,-INFINITY};
            for (UINT dz=0;dz<2;++dz) for (UINT dx=0;dx<2;++dx)
            {
                const auto h=parent.ranges[size_t(std::min(z*2+dz,height-1))*width+std::min(x*2+dx,width-1)];
                range.x=std::min(range.x,h.x); range.y=std::max(range.y,h.y);
            }
            next.ranges[size_t(z)*next.width+x]=range;
        }
        width=next.width; height=next.height;
        levels.push_back(std::move(next));
    }
}

DirectX::XMFLOAT2 VS64::Renderer::HeightBounds::Query(double x0,double z0,double x1,double z1) const
{
    const auto& leaf=levels.front();
    // Include both bilinear support texels, including non-power-of-two borders.
    const double halo=1.e-6*(1+std::max({std::abs(x0),std::abs(z0),std::abs(x1),std::abs(z1)}));
    const UINT ax=UINT(std::clamp(std::floor(x0-halo),0.0,double(leaf.width-1)));
    const UINT az=UINT(std::clamp(std::floor(z0-halo),0.0,double(leaf.height-1)));
    const UINT bx=UINT(std::clamp(std::ceil(x1+halo),0.0,double(leaf.width-1)));
    const UINT bz=UINT(std::clamp(std::ceil(z1+halo),0.0,double(leaf.height-1)));
    const UINT level=std::min(UINT(std::bit_width(std::max(bx-ax,bz-az))),UINT(levels.size()-1));
    const auto& bounds=levels[level];
    DirectX::XMFLOAT2 result{INFINITY,-INFINITY};
    // At most four entries, regardless of the rectangle's size.
    for (UINT z=az>>level;z<=(bz>>level);++z) for (UINT x=ax>>level;x<=(bx>>level);++x)
    {
        const auto h=bounds.ranges[size_t(z)*bounds.width+x];
        result.x=std::min(result.x,h.x); result.y=std::max(result.y,h.y);
    }
    const float epsilon=1.e-5f*(1+std::max(std::abs(result.x),std::abs(result.y)));
    result.x-=epsilon; result.y+=epsilon;
    return result;
}

DirectX::XMFLOAT2 VS64::Renderer::HeightBounds::QueryWrapped(double x0,double z0,double x1,double z1) const
{
    struct Intervals { std::array<std::pair<double,double>,2> parts; UINT count; };
    auto split=[](double lo,double hi,UINT size)->Intervals
    {
        const double halo=1.e-6*(1+std::max(std::abs(lo),std::abs(hi)));
        const double first=std::floor(lo-halo), count=std::ceil(hi+halo)-first+1;
        if (count>=size) return {{{{0,double(size-1)},{0,0}}},1};
        const double start=first-std::floor(first/size)*size, end=start+count-1;
        if (end<size) return {{{{start,end},{0,0}}},1};
        return {{{{start,double(size-1)},{0,end-size}}},2};
    };
    const auto x=split(x0,x1,levels.front().width), z=split(z0,z1,levels.front().height);
    DirectX::XMFLOAT2 result{INFINITY,-INFINITY};
    for (UINT iz=0;iz<z.count;++iz) for (UINT ix=0;ix<x.count;++ix)
    {
        const auto range=Query(x.parts[ix].first,z.parts[iz].first,x.parts[ix].second,z.parts[iz].second);
        result.x=std::min(result.x,range.x); result.y=std::max(result.y,range.y);
    }
    return result;
}

void VS64::Renderer::UploadTerrain(TerrainResources& r, const VoxelTerrain& t)
{
    if (r.revision == t.m_mapsRevision && r.detailRevision == t.m_detailRevision) return;
    r.base.clear(); r.detail.clear(); r.columnBounds.reset();
    const UINT width=t.m_width, height=t.m_height;
    const size_t count=size_t(width)*height;
    r.hasDetail=t.m_detailSelection.size()==count && !t.m_detailHeightmap.empty() && !t.m_detailColormap.empty();
    auto texture = [&](UINT w, UINT h, ezD3D12::TextureFormat format, const void* data, size_t bytes) {
        auto result=std::make_unique<ezD3D12::Texture2D>(graphicsContext,w,h,format);
        graphicsContext.UploadTexture(*result,data,bytes);
        return result;
    };
    const UINT8 zero=0;
    r.selection=texture(r.hasDetail?width:1,r.hasDetail?height:1,ezD3D12::TextureFormat::R8_UInt,
        r.hasDetail?t.m_detailSelection.data():&zero,r.hasDetail?count:1);

    // All tile resolutions stay resident. The GPU samples these directly;
    // camera movement never expands or uploads a world patch.
    UINT side=r.hasDetail?64:1;
    const UINT sourceColumns=r.hasDetail?t.m_detailWidth/64:1;
    const UINT tiles=r.hasDetail?(t.m_detailWidth/64)*(t.m_detailHeight/64):1;
    const UINT columns=std::min(16u,tiles); // Also accepts original vertical strips.
    std::vector<float> tileHeights(size_t(tiles)*side*side,0);
    std::vector<UINT32> tileColors(size_t(tiles)*side*side,0);
    if (r.hasDetail)
    {
        for (UINT tile=0;tile<tiles;++tile)
        {
            for (UINT y=0;y<64;++y) for (UINT x=0;x<64;++x)
            {
                const size_t i=size_t((tile/sourceColumns)*64+y)*t.m_detailWidth+(tile%sourceColumns)*64+x;
                const size_t d=size_t(tile)*4096+y*64+x;
                tileHeights[d]=float(t.m_detailHeightmap[i]);
                const UINT32 c=t.m_detailColormap[i];
                const UINT alpha=t.m_detailAlpha.empty()?c>>24:t.m_detailAlpha[i];
                UINT32 packed=alpha<<24;
                for (UINT shift=0;shift<24;shift+=8) packed|=((((c>>shift)&255)*alpha+127)/255)<<shift;
                tileColors[d]=packed;
            }
        }
    }
    r.detailPeak=*std::max_element(tileHeights.begin(),tileHeights.end())*(t.m_height_scale/128.f);
    std::vector<UINT32> tileAverages;
    for (;;)
    {
        const UINT rows=(tiles+columns-1)/columns, pitch=side+2;
        const UINT atlasWidth=columns*pitch, atlasHeight=rows*pitch;
        std::vector<float> heights(size_t(atlasWidth)*atlasHeight), lengths(heights.size());
        std::vector<UINT32> colors(size_t(atlasWidth)*atlasHeight);
        std::vector<float> tileLengths(tileHeights.size());
        for (UINT tile=0;tile<tiles;++tile)
        {
            auto values=LengthMap(tileHeights.data()+size_t(tile)*side*side,side,side,1.f/side);
            std::copy(values.begin(),values.end(),tileLengths.begin()+size_t(tile)*side*side);
        }
        for (UINT tile=0;tile<tiles;++tile) for (UINT y=0;y<pitch;++y) for (UINT x=0;x<pitch;++x)
        {
            const UINT sx=std::clamp(int(x)-1,0,int(side)-1), sy=std::clamp(int(y)-1,0,int(side)-1);
            const size_t s=size_t(tile)*side*side+sy*side+sx;
            const size_t d=size_t((tile/columns)*pitch+y)*atlasWidth+(tile%columns)*pitch+x;
            heights[d]=tileHeights[s]; colors[d]=tileColors[s]; lengths[d]=tileLengths[s];
        }
        DetailLevel level;
        level.tileSize=side; level.columns=columns;
        level.height=texture(atlasWidth,atlasHeight,ezD3D12::TextureFormat::R32_Float,heights.data(),heights.size()*4);
        level.color=texture(atlasWidth,atlasHeight,ezD3D12::TextureFormat::RGBA8_UNorm,colors.data(),colors.size()*4);
        level.length=texture(atlasWidth,atlasHeight,ezD3D12::TextureFormat::R32_Float,lengths.data(),lengths.size()*4);
        // Cache each used tile-pair border comparison, rather than expanding
        // the whole detailed world. Each cell stores a conservative seam slope.
        const bool hasEdges=r.hasDetail && side>1;
        std::vector<float> edges(hasEdges?count:1,0);
        if (hasEdges)
        {
            std::vector<float> pairs(size_t(tiles)*tiles*2,-1.f);
            auto edge=[&](UINT a,UINT b,bool vertical) {
                float& cached=pairs[(size_t(vertical)*tiles+a)*tiles+b];
                if (cached<0)
                {
                    cached=0;
                    for (UINT i=0;i<side;++i)
                    {
                        const size_t ia=size_t(a)*side*side+(vertical?(side-1)*side+i:i*side+side-1);
                        const size_t ib=size_t(b)*side*side+(vertical?i:i*side);
                        cached=std::max(cached,std::abs(tileHeights[ia]-tileHeights[ib]));
                    }
                }
                return cached;
            };
            auto id=[&](UINT x,UINT z){return t.m_detailSelection[size_t(z)*width+x];};
            for (UINT z=0;z<height;++z) for (UINT x=0;x<width;++x)
            {
                const UINT c=id(x,z);
                edges[size_t(z)*width+x]=2*side*std::max({
                    edge(id(x?x-1:t.m_tiling?width-1:0,z),c,false),edge(c,id(x+1<width?x+1:t.m_tiling?0:width-1,z),false),
                    edge(id(x,z?z-1:t.m_tiling?height-1:0),c,true),edge(c,id(x,z+1<height?z+1:t.m_tiling?0:height-1),true)});
            }
        }
        level.edgeLength=texture(hasEdges?width:1,hasEdges?height:1,ezD3D12::TextureFormat::R32_Float,edges.data(),edges.size()*4);
        r.detail.push_back(std::move(level));
        if (side==1) { tileAverages=tileColors; break; }
        const UINT next=side/2;
        std::vector<float> reducedHeight(size_t(tiles)*next*next);
        std::vector<UINT32> reducedColor(size_t(tiles)*next*next);
        for (UINT tile=0;tile<tiles;++tile) for (UINT y=0;y<next;++y) for (UINT x=0;x<next;++x)
        {
            const size_t s=size_t(tile)*side*side+y*2*side+x*2, d=size_t(tile)*next*next+y*next+x;
            reducedHeight[d]=std::max({tileHeights[s],tileHeights[s+1],tileHeights[s+side],tileHeights[s+side+1]});
            reducedColor[d]=AverageColor({tileColors[s],tileColors[s+1],tileColors[s+side],tileColors[s+side+1]});
        }
        tileHeights=std::move(reducedHeight); tileColors=std::move(reducedColor); side=next;
    }
    std::vector<SourceLevel> levels;
    SourceLevel base;
    base.width=width; base.height=height; base.heights.resize(count); base.colors=t.m_colormap;
    auto source=[&](UINT x,UINT y)->UINT { return t.m_heightmap[size_t(y)*width+x]; };
    for (UINT y=0;y<height;++y) for (UINT x=0;x<width;++x)
    {
        const UINT px=x?x-1:width-1, nx=x+1==width?0:x+1;
        const UINT py=y?y-1:height-1, ny=y+1==height?0:y+1;
        const UINT weighted=9*source(x,y)+3*(source(px,y)+source(nx,y)+source(x,py)+source(x,ny))
            +2*(source(px,py)+source(nx,py)+source(px,ny)+source(nx,ny));
        base.heights[size_t(y)*width+x]=((weighted*2259u)>>8)*(t.m_height_scale/256.f);
    }
    r.rawHeight=texture(width,height,ezD3D12::TextureFormat::R32_Float,base.heights.data(),count*4);
    auto rawLength=LengthMap(base.heights.data(),width,height,1.f,t.m_tiling);
    r.rawLength=texture(width,height,ezD3D12::TextureFormat::R32_Float,rawLength.data(),count*4);
    // DF2 adds each selected tile's 1x1 maximum to the coarse height field.
    // Fine levels use the unadjusted base plus raw detail instead. Subtracting
    // peaks from detail alone gives differently selected tiles different datums.
    if (r.hasDetail) for (size_t i=0;i<count;++i)
        base.heights[i]+=tileHeights[t.m_detailSelection[i]]*(t.m_height_scale/128.f);
    const auto range=std::minmax_element(base.heights.begin(),base.heights.end());
    r.minHeight=*range.first; r.maxHeight=*range.second;
    levels.push_back(std::move(base));
    // Coarse colors start from the reduced tile contribution, avoiding an
    // abrupt detail-color disappearance at the base-map boundary.
    std::vector<UINT32> coarseColors=t.m_colormap;
    if (r.hasDetail) for (size_t i=0;i<count;++i)
    {
        const UINT32 detail=tileAverages[t.m_detailSelection[i]], original=coarseColors[i];
        const UINT alpha=detail>>24; UINT32 color=0xff000000;
        for (UINT shift=0;shift<24;shift+=8)
            color|=std::min(255u,(((original>>shift)&255)*(255-alpha)+127)/255+((detail>>shift)&255))<<shift;
        coarseColors[i]=color;
    }
    while (levels.back().width>1 || levels.back().height>1)
    {
        const auto& parent=levels.back();
        SourceLevel child;
        child.width=(parent.width+1)/2; child.height=(parent.height+1)/2;
        const size_t n=size_t(child.width)*child.height;
        child.heights.resize(n); child.colors.resize(n);
        for (UINT y=0;y<child.height;++y) for (UINT x=0;x<child.width;++x)
        {
            std::array<std::pair<float,UINT32>,9> neighbors;
            UINT at=0;
            for (int dy=-1;dy<=1;++dy) for (int dx=-1;dx<=1;++dx)
            {
                const UINT sx=UINT((int(x*2)+dx+parent.width)%parent.width);
                const UINT sy=UINT((int(y*2)+dy+parent.height)%parent.height);
                const size_t s=size_t(sy)*parent.width+sx;
                neighbors[at++]={parent.heights[s],coarseColors[s]};
            }
            std::stable_sort(neighbors.begin(),neighbors.end(),[](auto a,auto b){return a.first>b.first;});
            const size_t d=size_t(y)*child.width+x;
            child.heights[d]=neighbors[0].first;
            UINT32 color=0xff000000;
            for (UINT shift=0;shift<24;shift+=8)
            {
                UINT sum=0;
                for (UINT i=0;i<9;++i) sum+=((neighbors[i].second>>shift)&255)*(i==0?4:i<3?3:1);
                color|=((sum+8)/16)<<shift;
            }
            child.colors[d]=color;
        }
        coarseColors=child.colors;
        levels.push_back(std::move(child));
    }
    float sourceStep=1.f;
    for (const auto& source:levels)
    {
        TerrainLevel level;
        level.width=source.width; level.height=source.height;
        level.bounds.Build(source.heights,source.width,source.height);
        level.heightTexture=texture(level.width,level.height,ezD3D12::TextureFormat::R32_Float,source.heights.data(),source.heights.size()*4);
        level.colorTexture=texture(level.width,level.height,ezD3D12::TextureFormat::RGBA8_UNorm,source.colors.data(),source.colors.size()*4);
        auto lengths=LengthMap(source.heights.data(),source.width,source.height,sourceStep,t.m_tiling);
        level.lengthTexture=texture(level.width,level.height,ezD3D12::TextureFormat::R32_Float,lengths.data(),lengths.size()*4);
        r.base.push_back(std::move(level));
        sourceStep*=2;
    }
    r.revision=t.m_mapsRevision; r.detailRevision=t.m_detailRevision;
}

void VS64::Renderer::RenderTerrainPass(FrameResources& frame, const Camera& camera)
{
    terrainResources.reserve(terrainResources.size()+terrainDraws.size());
    struct Request
    {
        TerrainResources* resources;
        TerrainConstants constants;
        UINT baseLevel, detailLevel;
    };
    std::vector<Request> requests;
    requests.reserve(128*terrainDraws.size());
    DirectX::XMFLOAT4X4 projection;
    DirectX::XMStoreFloat4x4(&projection,camera.GetProjectionMatrix(float(graphicsContext.GetWidth())/graphicsContext.GetHeight()));
    const double focal=.5*std::max(graphicsContext.GetWidth()*std::abs(double(projection._11)),graphicsContext.GetHeight()*std::abs(double(projection._22)));
    if (!std::isfinite(focal) || focal<=0 || !std::isfinite(camera.nearPlane) || camera.nearPlane<=0 ||
        !std::isfinite(camera.farPlane) || camera.farPlane<=camera.nearPlane)
        throw std::invalid_argument("Terrain requires a finite perspective camera.");
    for (const auto* terrain:terrainDraws)
    {
        if (terrain->m_renderMode!=TerrainRenderMode::Splats || terrain->m_generator) continue;
        auto found=std::find_if(terrainResources.begin(),terrainResources.end(),[&](const TerrainResources& r){return r.source.lock()==terrain->m_lifetime;});
        if (found==terrainResources.end()) { terrainResources.emplace_back(); found=std::prev(terrainResources.end()); found->source=terrain->m_lifetime; }
        auto& r=*found; UploadTerrain(r,*terrain);
        const auto space=GetTerrainSpace(*terrain,camera);
        const auto world=DirectX::XMLoadFloat4x4(&space.world);
        DirectX::XMVECTOR determinant;
        const auto inverse=DirectX::XMMatrixInverse(&determinant,world);
        const float det=DirectX::XMVectorGetX(determinant);
        if (!std::isfinite(det) || det==0) continue;
        const auto origin=space.origin;
        const auto localOrigin=space.localOrigin;
        DirectX::XMFLOAT4X4 inv;
        DirectX::XMStoreFloat4x4(&inv,inverse);
        const double scaleX=std::sqrt(double(inv._11)*inv._11+double(inv._21)*inv._21+double(inv._31)*inv._31);
        const double scaleZ=std::sqrt(double(inv._13)*inv._13+double(inv._23)*inv._23+double(inv._33)*inv._33);
        const double worldScale=std::max(double(DirectX::XMVectorGetX(DirectX::XMVector3Length(world.r[0]))),double(DirectX::XMVectorGetX(DirectX::XMVector3Length(world.r[2]))));
        if (!std::isfinite(scaleX) || !std::isfinite(scaleZ) || !std::isfinite(localOrigin.x) || !std::isfinite(localOrigin.z)) continue;
        const double rootRadius=terrain->m_lod0Radius, horizontal=terrain->m_scale;
        const auto wvp=world*DirectX::XMLoadFloat4x4(&viewProjection);
        const CenterFrustum frustum(wvp,
            1.f+float(terrain->m_ssTargetSize)/graphicsContext.GetWidth(),
            1.f+float(terrain->m_ssTargetSize)/graphicsContext.GetHeight());
        const auto localCamera=space.localCamera;
        const auto wedge=MakeViewWedge(DirectX::XMMatrixInverse(nullptr,wvp),localCamera,horizontal,
            1.f+float(terrain->m_ssTargetSize)/graphicsContext.GetWidth(),
            1.f+float(terrain->m_ssTargetSize)/graphicsContext.GetHeight());
        const double tangentX=(1.0+double(terrain->m_ssTargetSize)/graphicsContext.GetWidth())/std::abs(projection._11);
        const double tangentY=(1.0+double(terrain->m_ssTargetSize)/graphicsContext.GetHeight())/std::abs(projection._22);
        const double frustumFactor=std::sqrt(1+tangentX*tangentX+tangentY*tangentY);
        const double target=terrain->m_ssTargetSize*terrain->m_splatSpacingRatio;
        const int rootExponent=std::clamp(int(std::floor(std::log2(rootRadius*target/(2*focal*horizontal*worldScale)))),-12,24);
        const auto terrainBox=WorldBox(0,0,(terrain->m_width-1)*terrain->m_scale,(terrain->m_height-1)*terrain->m_scale,r.minHeight,r.maxHeight,world);
        const double camDistance=DirectX::XMVectorGetX(DirectX::XMVector3Length(DirectX::XMVectorSubtract(
            DirectX::XMLoadFloat3(&origin),DirectX::XMVectorZero())));
        const double distanceLimit=terrain->m_maxRenderDistance>0?terrain->m_maxRenderDistance:INFINITY;
        const double viewRadius=camera.farPlane*frustumFactor+camDistance+terrain->m_height_scale*2;
        const double maxRadius=std::min({terrain->m_tiling?viewRadius:std::sqrt(Distances(terrainBox,origin).second)+1.0,viewRadius,distanceLimit});
        const int firstBand=std::clamp(int(std::floor(std::log2(camera.nearPlane/rootRadius))),-12,0);
        // Bounds queries touch at most four hierarchy entries, never individual
        // source pixels or splats. Each band has at most 8x8 visibility blocks.
        for (int band=firstBand;band<256;++band)
        {
            const double nominalInner=band==firstBand?0:std::ldexp(rootRadius,band-1);
            if (nominalInner>maxRadius+terrain->m_lodOverlap) break;
            const double outer=std::min(std::ldexp(rootRadius,band),distanceLimit);
            if (outer<=std::max(0.0,nominalInner-terrain->m_lodOverlap)) continue;
            const UINT baseLevel=std::min(UINT(std::max(0,band-6)),UINT(r.base.size()-1));
            const UINT detailLevel=std::min(UINT(std::max(0,band)),UINT(r.detail.size()-1));
            const bool detailed=r.hasDetail && band<=6 && r.detail[detailLevel].tileSize>1;
            const double sourceSpacing=detailed?1.0/r.detail[detailLevel].tileSize:
                terrain->m_tiling?std::max(double(terrain->m_width)/r.base[baseLevel].width,
                    double(terrain->m_height)/r.base[baseLevel].height):std::ldexp(1.0,baseLevel);
            const float requested=std::ldexp(1.f,std::clamp(rootExponent+band,-12,24));
            const float step=CappedSplatStep(requested,sourceSpacing);
            const double mapOffsetX=space.offsetX/horizontal,mapOffsetZ=space.offsetZ/horizontal;
            const double phaseX=std::fmod(mapOffsetX,step),phaseZ=std::fmod(mapOffsetZ,step);
            const double footprint=step>requested?step*.5:0;
            const double overlap=band>0?terrain->m_lodOverlap:
                std::min(double(terrain->m_lodOverlap),step*horizontal*worldScale);
            const double lastMapX=terrain->m_tiling?INFINITY:std::floor((terrain->m_width-1)/double(step));
            const double lastMapZ=terrain->m_tiling?INFINITY:std::floor((terrain->m_height-1)/double(step));
            // Centers keep the original map lattice. Reject regions first;
            // the VS still performs exact per-center ownership and clipping.
            double x0=(localOrigin.x-outer*scaleX)/horizontal;
            double z0=(localOrigin.z-outer*scaleZ)/horizontal;
            double x1=(localOrigin.x+outer*scaleX)/horizontal;
            double z1=(localOrigin.z+outer*scaleZ)/horizontal;
            if (!terrain->m_tiling)
            {
                x0=std::max(0.0,x0); z0=std::max(0.0,z0);
                x1=std::min(double(terrain->m_width-1),x1); z1=std::min(double(terrain->m_height-1),z1);
            }
            if (!ClipToView(wedge,x0,z0,x1,z1,footprint)) continue;
            const double beginX=std::max(terrain->m_tiling?-INFINITY:0.0,std::ceil((x0+phaseX)/step));
            const double beginZ=std::max(terrain->m_tiling?-INFINITY:0.0,std::ceil((z0+phaseZ)/step));
            const double endX=std::min(lastMapX,std::floor((x1+phaseX)/step)), endZ=std::min(lastMapZ,std::floor((z1+phaseZ)/step));
            if (beginX>endX || beginZ>endZ) continue;
            if ((endX-beginX+1)*(endZ-beginZ+1)>std::numeric_limits<UINT>::max())
                throw std::overflow_error("Terrain lattice exceeds instanced draw capacity.");
            Request request{}; request.resources=&r; request.baseLevel=baseLevel; request.detailLevel=detailLevel;
            auto& c=request.constants;
            DirectX::XMStoreFloat4x4(&c.world,world);
            DirectX::XMStoreFloat4x4(&c.wvp,world*DirectX::XMLoadFloat4x4(&viewProjection));
            c.origin=origin; c.inner=float(std::max(0.0,nominalInner-overlap)); c.outer=float(outer);
            c.viewport={float(graphicsContext.GetWidth()),float(graphicsContext.GetHeight())}; c.splat=terrain->m_ssTargetSize;
            c.gridOrigin={float(beginX*step-phaseX),float(beginZ*step-phaseZ)}; c.step=step; c.horizontalScale=terrain->m_scale;
            c.sourceOrigin={float(mapOffsetX-std::floor(mapOffsetX/terrain->m_width)*terrain->m_width),
                float(mapOffsetZ-std::floor(mapOffsetZ/terrain->m_height)*terrain->m_height)};
            c.mapSize={terrain->m_width,terrain->m_height}; c.gridSize={UINT(endX-beginX+1),UINT(endZ-beginZ+1)};
            c.baseMapSize={r.base[baseLevel].width,r.base[baseLevel].height}; c.baseStep=std::ldexp(1.f,baseLevel);
            c.tileSize=r.detail[detailLevel].tileSize; c.columns=r.detail[detailLevel].columns;
            c.detailEnabled=r.hasDetail && band<=6; c.detailHeightScale=terrain->m_height_scale/128.f;
            c.tiled=terrain->m_tiling;
            c.generated=footprint>0?4:0; // Bit 2 expands source-limited footprints.
            const auto grid=c.gridSize;
            const UINT blockWidth=(grid.x+7)/8, blockHeight=(grid.y+7)/8;
            const UINT columns=(grid.x+blockWidth-1)/blockWidth;
            const UINT rows=(grid.y+blockHeight-1)/blockHeight;
            std::array<UINT,8> masks{};
            auto visit=[&](auto&& self,UINT column,UINT row,UINT span)->void
            {
                if (column>=columns || row>=rows) return;
                const UINT lastColumn=std::min(column+span,columns), lastRow=std::min(row+span,rows);
                const double ax=(beginX+column*blockWidth)*step-phaseX, az=(beginZ+row*blockHeight)*step-phaseZ;
                const double bx=(beginX+std::min(lastColumn*blockWidth,grid.x)-1)*step-phaseX;
                const double bz=(beginZ+std::min(lastRow*blockHeight,grid.y)-1)*step-phaseZ;
                auto query=[&](const HeightBounds& bounds,double x0,double z0,double x1,double z1)
                {
                    return terrain->m_tiling?bounds.QueryWrapped(x0,z0,x1,z1):bounds.Query(x0,z0,x1,z1);
                };
                const auto reference=query(r.base[0].bounds,ax+c.sourceOrigin.x,az+c.sourceOrigin.y,bx+c.sourceOrigin.x,bz+c.sourceOrigin.y);
                const auto distance=Distances(WorldBox(float(ax*horizontal),float(az*horizontal),
                    float(bx*horizontal),float(bz*horizontal),reference.x,reference.y,world),origin);
                if (distance.first>=double(c.outer)*c.outer || distance.second<double(c.inner)*c.inner) return;
                // All detailed heights lie within raw base +/- the library's
                // maximum contribution relative to the compensated reference.
                auto rendered=reference;
                if (c.detailEnabled && c.tileSize>1)
                {
                    rendered.x-=r.detailPeak; rendered.y+=r.detailPeak;
                }
                else if (baseLevel!=0)
                {
                    const double sx=terrain->m_tiling?double(c.baseMapSize.x)/c.mapSize.x:1.0/c.baseStep;
                    const double sz=terrain->m_tiling?double(c.baseMapSize.y)/c.mapSize.y:1.0/c.baseStep;
                    rendered=query(r.base[baseLevel].bounds,(ax+c.sourceOrigin.x)*sx,(az+c.sourceOrigin.y)*sz,
                        (bx+c.sourceOrigin.x)*sx,(bz+c.sourceOrigin.y)*sz);
                }
                const int visibility=frustum.Classify((ax-footprint)*horizontal,(az-footprint)*horizontal,
                    (bx+footprint)*horizontal,(bz+footprint)*horizontal,rendered);
                if (visibility<0) return;
                if (span==1 || (visibility>0 && distance.first>=double(c.inner)*c.inner && distance.second<double(c.outer)*c.outer))
                {
                    const UINT bits=((1u<<(lastColumn-column))-1)<<column;
                    for (UINT z=row;z<lastRow;++z) masks[z]|=bits;
                    return;
                }
                const UINT half=span/2;
                self(self,column,row,half); self(self,column+half,row,half);
                self(self,column,row+half,half); self(self,column+half,row+half,half);
            };
            visit(visit,0,0,8);
            // Merge equal row masks. Within each strip the GPU traverses rows
            // and surviving columns in the original order, preserving depth ties.
            for (UINT row=0;row<rows;)
            {
                const UINT mask=masks[row], first=row++;
                while (row<rows && masks[row]==mask) ++row;
                if (!mask) continue;
                Request strip=request;
                auto& s=strip.constants;
                s.gridOrigin.y=float((beginZ+first*blockHeight)*step-phaseZ);
                s.gridSize.y=std::min(row*blockHeight,grid.y)-first*blockHeight;
                if (mask!=((1u<<columns)-1))
                {
                    s.blockWidth=blockWidth; s.fullWidth=grid.x;
                    UINT at=0;
                    for (UINT x=0;x<columns;++x) if (mask&(1u<<x)) s.packedColumns|=x<<(3*at++);
                    s.gridSize.x=at*blockWidth;
                }
                requests.push_back(strip);
            }
        }
    }
    if (requests.empty()) return;
    constexpr size_t stride=ezD3D12::Buffer::ConstantAlignment;
    // Reserve even bands currently outside the finite map, so walking into it
    // does not grow the per-frame constants allocation either.
    const size_t constantsBytes=terrainDraws.size()*(256+12)*8*stride;
    if (!frame.terrainConstants || frame.terrainConstants->GetCapacity()<constantsBytes)
        frame.terrainConstants=std::make_unique<ezD3D12::Buffer>(graphicsContext,constantsBytes,stride);
    std::stable_sort(requests.begin(),requests.end(),[](const Request& a,const Request& b){return a.constants.outer>b.constants.outer;});
    size_t offset=0;
    terrainPipeline->Bind(graphicsContext);
    TerrainResources* bound=nullptr;
    UINT boundBase=0,boundDetail=0; bool boundFine=false;
    for (auto& request:requests)
    {
        const auto& r=*request.resources;
        const bool fine=request.constants.detailEnabled && request.constants.tileSize>1;
        if (bound!=&r || boundBase!=request.baseLevel || boundDetail!=request.detailLevel || boundFine!=fine)
        {
            graphicsContext.BindTexture(1,*r.base[request.baseLevel].heightTexture);
            graphicsContext.BindTexture(2,*r.base[request.baseLevel].colorTexture);
            graphicsContext.BindTexture(3,*r.selection);
            graphicsContext.BindTexture(4,*r.detail[request.detailLevel].height);
            graphicsContext.BindTexture(5,*r.detail[request.detailLevel].color);
            graphicsContext.BindTexture(6,*r.base[0].heightTexture);
            graphicsContext.BindTexture(7,*r.rawHeight);
            graphicsContext.BindTexture(8,fine?*r.rawLength:*r.base[request.baseLevel].lengthTexture);
            graphicsContext.BindTexture(9,*r.detail[request.detailLevel].length);
            graphicsContext.BindTexture(10,*r.detail[request.detailLevel].edgeLength);
            bound=request.resources; boundBase=request.baseLevel; boundDetail=request.detailLevel; boundFine=fine;
        }
        frame.terrainConstants->SetData(&request.constants,sizeof(TerrainConstants),offset);
        graphicsContext.BindConstantBuffer(0,*frame.terrainConstants,offset);
        graphicsContext.Draw(4,request.constants.gridSize.x*request.constants.gridSize.y);
        ++frame.terrainDrawCount;
        offset+=stride;
    }
}

void VS64::Renderer::RenderGeneratedTerrain(FrameResources& frame, const Camera& camera)
{
    struct Request { const GeneratedTerrainTile* tile; TerrainConstants constants; };
    std::vector<Request> requests;
    DirectX::XMFLOAT4X4 projection;
    DirectX::XMStoreFloat4x4(&projection,camera.GetProjectionMatrix(float(graphicsContext.GetWidth())/graphicsContext.GetHeight()));
    const double focal=.5*std::max(graphicsContext.GetWidth()*std::abs(double(projection._11)),graphicsContext.GetHeight()*std::abs(double(projection._22)));
    for (const auto* terrain:terrainDraws)
    {
        if (!terrain->m_generator || terrain->m_renderMode!=TerrainRenderMode::Splats) continue;
        auto found=std::find_if(generatedResources.begin(),generatedResources.end(),[&](const GeneratedResources& r){return r.source.lock()==terrain->m_lifetime;});
        if (found==generatedResources.end() || found->levels.empty()) continue;
        const auto& r=*found;
        const auto space=GetTerrainSpace(*terrain,camera);
        const auto world=DirectX::XMLoadFloat4x4(&space.world);
        DirectX::XMVECTOR determinant;
        const auto inverse=DirectX::XMMatrixInverse(&determinant,world);
        const float det=DirectX::XMVectorGetX(determinant);
        if (!std::isfinite(det) || det==0) continue;
        const auto s=terrain->transform.scale;
        const double minScale=std::min({std::abs(s.x),std::abs(s.y),std::abs(s.z)});
        const double worldScale=std::max(std::abs(s.x),std::abs(s.z));
        const auto origin=space.origin;
        const auto localOrigin=space.localOrigin,localCamera=space.localCamera;
        const auto wvp=world*DirectX::XMLoadFloat4x4(&viewProjection);
        const float marginX=1.f+float(terrain->m_ssTargetSize)/graphicsContext.GetWidth();
        const float marginY=1.f+float(terrain->m_ssTargetSize)/graphicsContext.GetHeight();
        const CenterFrustum frustum(wvp,marginX,marginY);
        const auto wedge=MakeViewWedge(DirectX::XMMatrixInverse(nullptr,wvp),localCamera,1,marginX,marginY);
        const double root=terrain->m_lod0Radius;
        const int exponent=std::clamp(int(std::floor(std::log2(root*terrain->m_ssTargetSize*terrain->m_splatSpacingRatio/(2*focal*worldScale)))),-12,24);
        const double limit=terrain->m_maxRenderDistance>0?terrain->m_maxRenderDistance:INFINITY;
        const int firstBand=std::clamp(int(std::floor(std::log2(camera.nearPlane/root))),-12,0);
        for (int band=firstBand;band<int(r.levels.size());++band)
        {
            const double nominal=band==firstBand?0:std::ldexp(root,band-1);
            if (nominal>limit+terrain->m_lodOverlap) break;
            const double outer=std::min(std::ldexp(root,band),limit);
            const auto& tile=r.levels[std::max(0,band)];
            const float requested=std::ldexp(1.f,std::clamp(exponent+band,-12,24));
            const float step=CappedSplatStep(requested,tile.sampleSpacing);
            const double phaseX=std::fmod(space.offsetX,step),phaseZ=std::fmod(space.offsetZ,step);
            const double footprint=step>requested?step*.5:0;
            const double overlap=band>0?terrain->m_lodOverlap:std::min(double(terrain->m_lodOverlap),step*worldScale);
            double x0=localOrigin.x-outer/minScale,z0=localOrigin.z-outer/minScale;
            double x1=localOrigin.x+outer/minScale,z1=localOrigin.z+outer/minScale;
            if (!ClipToView(wedge,x0,z0,x1,z1,footprint)) continue;
            const double bx=std::ceil((x0+phaseX)/step),bz=std::ceil((z0+phaseZ)/step);
            const double ex=std::floor((x1+phaseX)/step),ez=std::floor((z1+phaseZ)/step);
            if (bx>ex || bz>ez) continue;
            if ((ex-bx+1)*(ez-bz+1)>UINT_MAX) throw std::overflow_error("Generated splat lattice exceeds draw capacity.");
            TerrainConstants c{};
            DirectX::XMStoreFloat4x4(&c.world,world);
            DirectX::XMStoreFloat4x4(&c.wvp,wvp);
            c.origin=origin; c.inner=float(std::max(0.0,nominal-overlap)); c.outer=float(outer);
            c.viewport={float(graphicsContext.GetWidth()),float(graphicsContext.GetHeight())}; c.splat=terrain->m_ssTargetSize;
            c.gridOrigin={float(bx*step-phaseX),float(bz*step-phaseZ)}; c.step=step; c.horizontalScale=1;
            c.gridSize={UINT(ex-bx+1),UINT(ez-bz+1)};
            c.mapSize=c.baseMapSize={tile.height->GetWidth(),tile.height->GetHeight()};
            c.baseStep=c.sourceSpacing=tile.sampleSpacing; c.generated=(terrain->m_seaSurface?3u:1u);
            // Generated sources use baseMapSize only. Pack the curvature
            // parameters in the otherwise unused loaded-map fields.
            if(terrain->m_radius>0)
            {
                c.generated|=16;
                c.mapSize={std::bit_cast<UINT>(localCamera.x),std::bit_cast<UINT>(localCamera.z)};
                c.tileSize=std::bit_cast<UINT>(terrain->m_radius);
            }
            if (footprint>0) c.generated|=4;
            c.blockPadding=std::bit_cast<UINT>(terrain->m_generator->getDepthGenerator().seaLevel);
            if (terrain==weatherSource && terrain->m_seaSurface)
            {
                c.generated|=8;
                c.detailHeightScale=terrain->m_weatherTime; // No detail atlas on generated terrain.
            }
            c.sourceOrigin={float(double(tile.region.originX)*terrain->m_generator->getLOD0SampleSpacing()-tile.sampleSpacing-space.offsetX),
                float(double(tile.region.originZ)*terrain->m_generator->getLOD0SampleSpacing()-tile.sampleSpacing-space.offsetZ)};
            const auto grid=c.gridSize;
            const UINT blockWidth=(grid.x+7)/8,blockHeight=(grid.y+7)/8;
            const UINT columns=(grid.x+blockWidth-1)/blockWidth,rows=(grid.y+blockHeight-1)/blockHeight;
            std::array<UINT,8> masks{};
            // CPU tests use analytical height limits, never generated pixel data.
            // They are conservative; precise slope/height work stays on the GPU.
            for (UINT z=0;z<rows;++z) for (UINT x=0;x<columns;++x)
            {
                const float ax=float((bx+x*blockWidth)*step-phaseX),az=float((bz+z*blockHeight)*step-phaseZ);
                const float hx=float((bx+std::min((x+1)*blockWidth,grid.x)-1)*step-phaseX);
                const float hz=float((bz+std::min((z+1)*blockHeight,grid.y)-1)*step-phaseZ);
                const auto distances=Distances(WorldBox(ax,az,hx,hz,r.minHeight,r.maxHeight,world),origin);
                if (distances.first>=double(c.outer)*c.outer || distances.second<double(c.inner)*c.inner ||
                    frustum.Classify(ax-footprint,az-footprint,hx+footprint,hz+footprint,{r.minHeight,r.maxHeight})<0) continue;
                masks[z]|=1u<<x;
            }
            for (UINT row=0;row<rows;)
            {
                const UINT mask=masks[row],first=row++;
                while (row<rows && masks[row]==mask) ++row;
                if (!mask) continue;
                auto strip=c;
                strip.gridOrigin.y=float((bz+first*blockHeight)*step-phaseZ);
                strip.gridSize.y=std::min(row*blockHeight,grid.y)-first*blockHeight;
                if (mask!=((1u<<columns)-1))
                {
                    strip.blockWidth=blockWidth; strip.fullWidth=grid.x;
                    UINT at=0;
                    for (UINT x=0;x<columns;++x) if (mask&(1u<<x)) strip.packedColumns|=x<<(3*at++);
                    strip.gridSize.x=at*blockWidth;
                }
                requests.push_back({&tile,strip});
            }
        }
    }
    if (requests.empty()) return;
    std::stable_sort(requests.begin(),requests.end(),[](const Request& a,const Request& b){return a.constants.outer>b.constants.outer;});
    constexpr size_t stride=ezD3D12::Buffer::ConstantAlignment;
    const size_t capacity=std::max(requests.size(),terrainDraws.size()*size_t(256))*stride;
    if (!frame.generatedConstants || frame.generatedConstants->GetCapacity()<capacity)
        frame.generatedConstants=std::make_unique<ezD3D12::Buffer>(graphicsContext,capacity,stride);
    terrainPipeline->Bind(graphicsContext);
    const GeneratedTerrainTile* bound=nullptr;
    size_t offset=0;
    for (const auto& request:requests)
    {
        if (bound!=request.tile)
        {
            bound=request.tile;
            graphicsContext.BindTexture(1,*bound->height);
            graphicsContext.BindTexture(2,*bound->color);
            graphicsContext.BindTexture(3,*generatedSelection);
            graphicsContext.BindTexture(4,*bound->water);
            graphicsContext.BindTexture(5,*generatedColor);
            graphicsContext.BindTexture(6,*bound->height);
            graphicsContext.BindTexture(7,*bound->height);
            graphicsContext.BindTexture(8,*bound->length);
            graphicsContext.BindTexture(9,*generatedZero);
            graphicsContext.BindTexture(10,*generatedZero);
        }
        frame.generatedConstants->SetData(&request.constants,sizeof(TerrainConstants),offset);
        graphicsContext.BindConstantBuffer(0,*frame.generatedConstants,offset);
        graphicsContext.Draw(4,request.constants.gridSize.x*request.constants.gridSize.y);
        offset+=stride; ++frame.terrainDrawCount;
    }
}
