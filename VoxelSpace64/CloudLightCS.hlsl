#include "Clouds.hlsli"
cbuffer SolarLight : register(b0) { float3 Light; };
StructuredBuffer<float> field : register(t0);
RWByteAddressBuffer pixels : register(u0);

[numthreads(8,8,1)]
void CSMain(uint3 id:SV_DispatchThreadID)
{
    if(id.y>=Rows) return;
    // Slice zero caches the sunlight arriving at the bottom of the deck.
    int z=int(id.z)-1;
    float density=0;
    if(z>=0) density=field[CloudIndex(uint3(id.xy,z))];
    uint rgba=0;
    if(density>0 || z<0)
    {
        float optical=0;
        // At low elevations take short, nearly horizontal samples so a
        // ray cannot jump through a cloud between successive layers.
        float3 dir=Light/max(.50,Light.y);
        [loop] for(int i=1;i<=76 && optical<15;i++)
        {
            int layer=z+int(round(dir.y*i));
            if(layer>=(int)Layers) break;
            if(layer<0) continue;
            int2 q=int2(id.xy)+int2(round(dir.xz*i));
            uint2 xy=uint2(q-int2(0,1))&(CloudSide-1);
            optical+=field[CloudIndex(uint3(xy+uint2(0,1),layer))];
        }
        float h=saturate(z/float(Layers));
        float sun=exp2(-.34*optical);
        // Store sunlight and height, leaving the changing colors to the sky pass.
        uint3 rgb=uint3(round(float3(sun,sqrt(h),0)*density*255));
        rgba=z<0 ? uint(round((1-sun)*255)) :
            rgb.x|(rgb.y<<8)|(rgb.z<<16)|(uint(round(255*density))<<24);
    }
    pixels.Store(4*CloudIndex(id),rgba);
}
