#include "TerrainColumnMath.hlsli"
#include "Water.hlsli"
Texture2D<float> columnHeights[15] : register(t0);
Texture2D<float4> columnColors[15] : register(t16);
Texture2D<float> columnDetails[7] : register(t32);
Texture2D<float4> columnDetailColors[7] : register(t40);
Texture2D<uint> columnSelection : register(t48);
Texture2D<float> columnRaw : register(t49);
Texture2D<float> columnWater[15] : register(t56);
Texture2D<float2> columnClearance[15] : register(t72);
StructuredBuffer<float> columnBounds : register(t50);
SamplerState columnLinear : register(s0);
SamplerState columnNearest : register(s1);
SamplerState columnWrap : register(s2);
SamplerState columnNearestWrap : register(s3);

float2 GeneratedUV(float2 p,uint lod)
{
    float4 source=columnGeneratedLevels[min(lod,columnBaseCount-1)];
    return ((p-source.xy)/source.z+0.5)/source.w;
}

float2 ColumnCoordinate(float2 p)
{
    p+=asfloat(columnGeneratedPadding);
    return columnTiled ? p-floor(p/float2(columnMapSize))*float2(columnMapSize)
        : clamp(p,0.0,float2(columnMapSize-1));
}
int2 ColumnTexel(int2 p,int2 size)
{
    int2 q=select(p<0,p+size,p);
    q=select(q>=size,q-size,q);
    return columnTiled?q:clamp(p,int2(0,0),size-1);
}
float ColumnRead(Texture2D<float> source,float2 uv)
{
    return columnTiled?source.SampleLevel(columnWrap,uv,0):source.SampleLevel(columnLinear,uv,0);
}
float2 ColumnBaseUV(float2 p,uint mip)
{
    uint step=1u<<mip;
    uint2 size=(columnMapSize+step-1)/step;
    return columnTiled?p/float2(columnMapSize)+0.5/float2(size):(p/step+0.5)/float2(size);
}
float ColumnDetailAt(int2 p,uint lod,uint side)
{
    p=ColumnTexel(p,int2(columnMapSize*side));
    uint2 cell=uint2(p)/side, local=uint2(p)%side;
    uint tile=columnSelection.Load(int3(cell,0));
    uint2 origin=uint2(tile%columnAtlasColumns,tile/columnAtlasColumns)*(side+2);
    return columnDetails[NonUniformResourceIndex(lod)].Load(int3(origin+1+local,0));
}
float ColumnSurface(float2 unwrapped,out uint lod,out float distanceFromOrigin,out float3 slab,out float canopy)
{
    slab=0;
    canopy=0;
    if (columnGenerated)
    {
        float3 worldUp=normalize(mul(float4(0,1,0,0),columnWorld).xyz);
        float3 flatDelta=mul(float4(unwrapped.x,0,unwrapped.y,1),columnWorld).xyz-columnLODOrigin;
        lod=min(ColumnLOD(length(flatDelta-worldUp*dot(flatDelta,worldUp))),columnBaseCount-1);
        float height=0;
        // Refine source selection using the actual generated surface height.
        [unroll] for (uint iteration=0;iteration<2;++iteration)
        {
            height=columnHeights[NonUniformResourceIndex(lod)].SampleLevel(columnLinear,GeneratedUV(unwrapped,lod),0);
            if(columnGenerated&2) height=max(height,columnWater[NonUniformResourceIndex(lod)].SampleLevel(columnLinear,GeneratedUV(unwrapped,lod),0));
            float3 delta=mul(float4(unwrapped.x,height,unwrapped.y,1),columnWorld).xyz-columnLODOrigin;
#if VS64_COLUMN_LOD_BITS
            distanceFromOrigin=dot(delta,delta);
            uint next=(ColumnCeilLog2(distanceFromOrigin/(columnLOD0*columnLOD0))+1u)/2u;
#else
            distanceFromOrigin=length(delta);
            uint next=ColumnLOD(distanceFromOrigin);
#endif
            lod=min(next,columnBaseCount-1);
        }
        height=columnHeights[NonUniformResourceIndex(lod)].SampleLevel(columnLinear,GeneratedUV(unwrapped,lod),0);
        if(columnGenerated&2)
        {
            float plane=columnWater[NonUniformResourceIndex(lod)].SampleLevel(columnLinear,GeneratedUV(unwrapped,lod),0);
            [branch] if((columnGenerated&32) && height>plane-9 && columnGeneratedLevels[lod].z<=16)
            {
                float2 section=columnClearance[NonUniformResourceIndex(lod)].SampleLevel(columnLinear,GeneratedUV(unwrapped,lod),0);
                float gap=section.x*(1-smoothstep(8,24,columnGeneratedLevels[lod].z));
                if(gap>.04)
                {
                    // Positive beds are dry ledges. Negative beds are tidal caves.
                    float bed=section.y>0 ? section.y : -9;
                    slab=float3(height,plane+max(0,bed)+gap,bed);
                    height=min(height,plane+bed);
                }
            }
            height=(columnGenerated&8) ? WaterHeight(unwrapped,height,plane,columnSeaLevel,
                asfloat(columnGeneratedPadding.x),columnGeneratedLevels[lod].z) : max(height,plane);
        }
        float3 delta=mul(float4(unwrapped.x,height,unwrapped.y,1),columnWorld).xyz-columnLODOrigin;
#if VS64_COLUMN_LOD_BITS
        distanceFromOrigin=dot(delta,delta);
#else
        distanceFromOrigin=length(delta);
#endif
        // Only raise the projected silhouette. Ground, water, collision
        // and the terrain shadow cache still see the original surface.
        [branch] if((columnGenerated&64) && dot(delta,delta)>1400*1400 && height>columnSeaLevel)
        {
            float density=columnColors[NonUniformResourceIndex(lod)].SampleLevel(columnLinear,GeneratedUV(unwrapped,lod),0).a;
            // Only the horizon uses the terrain representation. Preserve
            // individual tree silhouettes throughout the mesh/card overlap.
            // Invert the V2 crown encoding before blending with the cards.
            if(columnGenerated&128) density+=3*max(0,density-.5);
            canopy=density*smoothstep(1400,1750,length(delta));
            height+=32*canopy;
            canopy=saturate(canopy);
        }
        return height;
    }
    float2 p=ColumnCoordinate(unwrapped);
    float reference=ColumnRead(columnHeights[0],(p+0.5)/float2(columnMapSize));
    float3 referencePosition=float3(unwrapped.x*columnScale,reference,unwrapped.y*columnScale);
    float3 delta=mul(float4(referencePosition,1),columnWorld).xyz-columnLODOrigin;
#if VS64_COLUMN_LOD_BITS
    distanceFromOrigin=dot(delta,delta); // Squared metric; ColumnOutsideLimit matches it.
    lod=(ColumnCeilLog2(distanceFromOrigin/(columnLOD0*columnLOD0))+1u)/2u;
#else
    distanceFromOrigin=length(delta);
    lod=ColumnLOD(distanceFromOrigin);
#endif
    uint base=min(lod>6?lod-6:0,columnBaseCount-1);
    if (columnHasDetail && lod<6)
    {
        uint side=64u>>lod;
        float2 pixel=p*side-0.5;
        int2 lo=int2(floor(pixel)); float2 t=frac(pixel);
        float detail=lerp(lerp(ColumnDetailAt(lo,lod,side),ColumnDetailAt(lo+int2(1,0),lod,side),t.x),
            lerp(ColumnDetailAt(lo+int2(0,1),lod,side),ColumnDetailAt(lo+1,lod,side),t.x),t.y);
        return ColumnRead(columnRaw,(p+0.5)/float2(columnMapSize))+detail*columnDetailScale;
    }
    return ColumnRead(columnHeights[NonUniformResourceIndex(base)],ColumnBaseUV(p,base));
}
uint ColumnColor(float2 coordinate,uint lod,float canopy)
{
    if (columnGenerated)
    {
        lod=min(lod,columnBaseCount-1);
        float4 color=columnColors[NonUniformResourceIndex(lod)].SampleLevel(
            columnNearest,GeneratedUV(coordinate,lod),0);
        // Keep some of the exposed rock between individual hanging shrubs.
        // The filtered canopy drives the silhouette. Read the cliff flag
        // from the nearest texel so it never interpolates across trees.
        bool thicket=canopy>0 && columnGeneratedLevels[lod].z>=4 && (uint(round(color.a*255))&1)!=0;
        float3 leaves=lerp(float3(.058,.184,.089),float3(.32,.484,.154),saturate(canopy*.95));
        if(thicket)
        {
            float light=saturate(.14+.78*canopy+.40*frac(color.a*173));
            leaves=lerp(float3(.035,.16,.06),float3(.30,.59,.10),light);
        }
        color.rgb=lerp(color.rgb,leaves,smoothstep(0,.26,canopy)*.89);
        uint3 rgb=uint3(round(color.rgb*255));
        uint code=255;
        if(columnGenerated&8)
        {
            float2 uv=GeneratedUV(coordinate,lod);
            code=WaterCode(columnWater[NonUniformResourceIndex(lod)].SampleLevel(columnLinear,uv,0)-
                columnHeights[NonUniformResourceIndex(lod)].SampleLevel(columnLinear,uv,0));
        }
        // Match the direct plant draw's leaf lighting on dense patches.
        if(thicket && canopy>.11 && code==255) code=254;
        if((columnGenerated&32) && code==255 && round(color.a*255)==11) code=253;
        return rgb.x|(rgb.y<<8)|(rgb.z<<16)|(code<<24);
    }
    float2 p=ColumnCoordinate(coordinate);
    uint base=min(lod>6?lod-6:0,columnBaseCount-1);
    float2 uv=ColumnBaseUV(p,base);
    float3 color=columnTiled?columnColors[NonUniformResourceIndex(base)].SampleLevel(columnNearestWrap,uv,0).rgb
        :columnColors[NonUniformResourceIndex(base)].SampleLevel(columnNearest,uv,0).rgb;
    if (columnHasDetail && lod<=6)
    {
        uint side=64u>>lod;
        uint tile=columnSelection.Load(int3(ColumnTexel(int2(floor(p)),int2(columnMapSize)),0));
        uint2 origin=uint2(tile%columnAtlasColumns,tile/columnAtlasColumns)*(side+2);
        uint2 size; columnDetailColors[NonUniformResourceIndex(lod)].GetDimensions(size.x,size.y);
        float4 detail=columnDetailColors[NonUniformResourceIndex(lod)].SampleLevel(columnNearest,
            (float2(origin)+1+frac(p)*side)/float2(size),0);
        if (side>1) color=columnTiled?columnColors[0].SampleLevel(columnWrap,uv,0).rgb:columnColors[0].SampleLevel(columnLinear,uv,0).rgb;
        color=color*(1-detail.a)+detail.rgb;
    }
    uint3 rgb=uint3(round(saturate(color)*255));
    return rgb.x|(rgb.y<<8)|(rgb.z<<16)|0xff000000;
}
float ColumnMaximum(float2 lo,float2 hi,float padding)
{
    // A safe analytical bound avoids CPU readback. A per-region GPU hierarchy
    // can tighten this later without changing the terrain source interface.
    if (columnGenerated) return columnMaxHeight+1.e-3;
    lo+=asfloat(columnGeneratedPadding); hi+=asfloat(columnGeneratedPadding);
    lo-=padding; hi+=padding;
    if (columnTiled)
    {
        float2 extent=hi-lo;
        lo=lo-floor(lo/float2(columnMapSize))*float2(columnMapSize);
        hi=lo+extent;
        // Conservative seam fallback; subdivision will localize the query.
        if (any(hi>=float2(columnMapSize)) || any(extent>=float2(columnMapSize))) return columnMaxHeight+columnDetailPeak;
    }
    uint2 a=uint2(clamp(floor(lo),0.0,float2(columnMapSize-1)));
    uint2 b=uint2(clamp(ceil(hi),0.0,float2(columnMapSize-1)));
    uint delta=max(b.x-a.x,b.y-a.y);
    uint mip=min(delta?uint(firstbithigh(delta))+1:0,columnBoundsCount-1);
    a>>=mip; b>>=mip;
    uint width=(columnMapSize.x+(1u<<mip)-1)>>mip;
    uint offset=columnBoundOffsets[mip/4][mip%4];
    float h=max(max(columnBounds[offset+a.y*width+a.x],columnBounds[offset+b.y*width+b.x]),
        max(columnBounds[offset+b.y*width+a.x],columnBounds[offset+a.y*width+b.x]));
    return h+columnDetailPeak+1.e-3;
}
