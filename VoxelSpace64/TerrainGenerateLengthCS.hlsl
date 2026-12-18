#include "TerrainGenerationConstants.hlsli"
ByteAddressBuffer heights : register(t0);
RWByteAddressBuffer lengths : register(u0);
float Height(int2 p)
{
    p = clamp(p, int2(0,0), int2(outputSize)-1);
    return asfloat(heights.Load(p.y*rowPitch+p.x*4));
}
[numthreads(8,8,1)]
void CSMain(uint3 id : SV_DispatchThreadID)
{
    if (any(id.xy >= outputSize)) return;
    float slope = 0;
    [unroll] for (int z=-1; z<=1; ++z)
    [unroll] for (int x=-1; x<=1; ++x)
    {
        int2 p = int2(id.xy)+int2(x,z);
        float h = Height(p);
        float dx = max(abs(h-Height(p+int2(-1,0))),abs(h-Height(p+int2(1,0))));
        float dz = max(abs(h-Height(p+int2(0,-1))),abs(h-Height(p+int2(0,1))));
        slope = max(slope,(dx+dz)/(lod0Spacing*sampleStep));
    }
    lengths.Store(id.y*rowPitch+id.x*4,asuint(slope));
}
