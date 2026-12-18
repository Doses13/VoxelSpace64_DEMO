#include "Water.hlsli"
Texture2D<float> baseHeight : register(t0);
Texture2D<float4> baseColor : register(t1);
Texture2D<uint> selection : register(t2);
Texture2D<float> detailHeight : register(t3); // Generated sources reuse this slot for local water level.
Texture2D<float4> detailColor : register(t4); // Premultiplied RGB and blend alpha.
Texture2D<float> referenceHeight : register(t5);
Texture2D<float> rawBaseHeight : register(t6);
Texture2D<float> surfaceLength : register(t7);
Texture2D<float> detailLength : register(t8);
Texture2D<float> edgeLength : register(t9);
SamplerState linearClamp : register(s0);
SamplerState nearestClamp : register(s1);
SamplerState linearWrap : register(s2);
SamplerState nearestWrap : register(s3);

float2 MapCoordinate(float2 coordinate)
{
    return tiled ? coordinate-floor(coordinate/float2(mapSize))*float2(mapSize)
        : clamp(coordinate,0.0,float2(mapSize-1));
}

int2 ResolveTexel(int2 texel,int2 size)
{
    // MapCoordinate already reduced the center to one map period; bilinear
    // neighbors can cross an edge by only one texel. Avoid integer division.
    int2 wrapped = select(texel<0,texel+size,texel);
    wrapped = select(wrapped>=size,wrapped-size,wrapped);
    return tiled ? wrapped : clamp(texel,int2(0,0),size-1);
}

uint SelectionAt(float2 coordinate)
{
    return selection.Load(int3(ResolveTexel(int2(floor(coordinate)),int2(mapSize)),0));
}

float ReadHeight(Texture2D<float> source,float2 uv)
{
    return tiled ? source.SampleLevel(linearWrap,uv,0) : source.SampleLevel(linearClamp,uv,0);
}

float2 BaseUV(float2 coordinate)
{
    // Normalized periods also work for odd map sizes and their rounded-up mips.
    return tiled ? coordinate/float2(mapSize)+0.5/float2(baseMapSize)
        : (coordinate/baseSampleStep+0.5)/float2(baseMapSize);
}

float ReferenceAt(float2 coordinate)
{
    if (generated&1)
    {
        float2 uv=((coordinate-sourceOrigin)/sourceSpacing+0.5)/float2(baseMapSize);
        float height=baseHeight.SampleLevel(linearClamp,uv,0);
        if (generated&8) return WaterHeight(coordinate,height,detailHeight.SampleLevel(linearClamp,uv,0),
            asfloat(blockPadding),detailHeightScale,sourceSpacing);
        return generated&2 ? max(height,detailHeight.SampleLevel(linearClamp,uv,0)) : height;
    }
    return ReadHeight(referenceHeight,(MapCoordinate(coordinate)+0.5)/float2(mapSize));
}

float HeightAt(float2 coordinate);

float SplatDrop(float2 coordinate,float height,float slope,float sourceStep)
{
    float reach=slope*sampleStep;
    // The precomputed neighborhood covers nearby texels. A coarser lattice
    // can step across an entire narrow cliff, landing on a flat top where the
    // local slope is zero. Only that sparse case needs actual neighbor heights.
    [branch] if (sampleStep>2*sourceStep)
    {
        [unroll] for (int z=-1;z<=1;++z)
        [unroll] for (int x=-1;x<=1;++x)
            if (x!=0 || z!=0)
                reach=max(reach,height-HeightAt(coordinate+float2(x,z)*sampleStep));
    }
    return reach;
}

float DownwardReach(float2 coordinate,float height)
{
    if (generated&1)
    {
        float2 uv=((coordinate-sourceOrigin)/sourceSpacing+0.5)/float2(baseMapSize);
        if ((generated&2) && baseHeight.SampleLevel(linearClamp,uv,0)<detailHeight.SampleLevel(linearClamp,uv,0))
            return (generated&8) ? min(.34,.16*sampleStep) : 0;
        // Only the upper sample stretches down; its lower neighbor does not
        // stretch up to meet it. Cover the full center-to-center height change.
        return SplatDrop(coordinate,height,surfaceLength.SampleLevel(linearClamp,uv,0),sourceSpacing);
    }
    coordinate = MapCoordinate(coordinate);
    bool fine = detailEnabled && tileSize > 1;
    float2 uv = fine ? (coordinate+0.5)/float2(mapSize)
        : BaseUV(coordinate);
    float slope = ReadHeight(surfaceLength,uv);
    if (tiled && !fine) slope *= max(baseSampleStep*baseMapSize.x/mapSize.x,baseSampleStep*baseMapSize.y/mapSize.y);
    if (fine)
    {
        uint tile = SelectionAt(coordinate);
        uint2 origin = uint2(tile%atlasColumns,tile/atlasColumns)*(tileSize+2);
        uint2 size; detailLength.GetDimensions(size.x,size.y);
        float2 local = frac(coordinate);
        float2 detailUV = (float2(origin)+1.0+local*tileSize)/float2(size);
        float detailSlope = detailLength.SampleLevel(linearClamp,detailUV,0);
        float edgeDistance = min(min(local.x,local.y),min(1-local.x,1-local.y));
        if (edgeDistance <= sampleStep+1.0/tileSize)
            detailSlope = max(detailSlope,tiled ? edgeLength.SampleLevel(nearestWrap,(coordinate+0.5)/float2(mapSize),0)
                : edgeLength.SampleLevel(nearestClamp,(coordinate+0.5)/float2(mapSize),0));
        slope += detailSlope*detailHeightScale;
    }
    float sourceStep=fine?1.0/tileSize:tiled?min(float(mapSize.x)/baseMapSize.x,float(mapSize.y)/baseMapSize.y):baseSampleStep;
    return SplatDrop(coordinate,height,slope,sourceStep);
}

float DetailHeightAt(int2 texel)
{
    // Virtual neighbors resolve their own selection cell; atlas neighbors may
    // be unrelated tiles. This also keeps filtering at map borders in bounds.
    texel = ResolveTexel(texel,int2(mapSize*tileSize));
    uint2 cell = uint2(texel) / tileSize;
    uint2 local = uint2(texel) % tileSize;
    uint tile = selection.Load(int3(cell,0));
    uint2 origin = uint2(tile % atlasColumns, tile / atlasColumns) * (tileSize + 2);
    return detailHeight.Load(int3(origin + 1 + local,0));
}

float HeightAt(float2 coordinate)
{
    if (generated&1) return ReferenceAt(coordinate);
    coordinate = MapCoordinate(coordinate);
    if (detailEnabled && tileSize > 1)
    {
        float2 pixel = coordinate * tileSize - 0.5;
        int2 lo = int2(floor(pixel));
        float2 t = frac(pixel);
        float detail = lerp(lerp(DetailHeightAt(lo),DetailHeightAt(lo+int2(1,0)),t.x),
            lerp(DetailHeightAt(lo+int2(0,1)),DetailHeightAt(lo+int2(1,1)),t.x),t.y);
        return ReadHeight(rawBaseHeight,(coordinate+0.5)/float2(mapSize))
            + detail * detailHeightScale;
    }
    return ReadHeight(baseHeight,BaseUV(coordinate));
}

uint ColorAt(float2 coordinate)
{
    if (generated&1)
    {
        float2 uv=((coordinate-sourceOrigin)/sourceSpacing+0.5)/float2(baseMapSize);
        float3 color=baseColor.SampleLevel(nearestClamp,uv,0).rgb;
        uint code=255;
        if (generated&8) code=WaterCode(detailHeight.SampleLevel(linearClamp,uv,0)-baseHeight.SampleLevel(linearClamp,uv,0));
        uint3 rgb=uint3(round(color*255));
        return rgb.x|(rgb.y<<8)|(rgb.z<<16)|(code<<24);
    }
    coordinate = MapCoordinate(coordinate);
    float2 uv = BaseUV(coordinate);
    float3 color = tiled ? baseColor.SampleLevel(nearestWrap,uv,0).rgb : baseColor.SampleLevel(nearestClamp,uv,0).rgb;
    if (detailEnabled)
    {
        uint tile = SelectionAt(coordinate);
        uint2 origin = uint2(tile % atlasColumns,tile / atlasColumns) * (tileSize+2);
        uint2 size; detailColor.GetDimensions(size.x,size.y);
        float2 detailUV = (float2(origin)+1.0+frac(coordinate)*tileSize)/float2(size);
        float4 detail = detailColor.SampleLevel(nearestClamp,detailUV,0);
        if (tileSize > 1) color = tiled ? baseColor.SampleLevel(linearWrap,uv,0).rgb : baseColor.SampleLevel(linearClamp,uv,0).rgb;
        color = color*(1.0-detail.a)+detail.rgb;
    }
    uint3 rgb = uint3(round(saturate(color)*255.0));
    return rgb.x | (rgb.y<<8) | (rgb.z<<16) | 0xff000000;
}
