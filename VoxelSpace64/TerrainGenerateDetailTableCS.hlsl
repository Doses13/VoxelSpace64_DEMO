#include "TerrainGenerationConstants.hlsli"
struct DetailLayer
{
    uint material; float tileMeters,heightStrength,colorStrength;
    float patchMeters,coverage,minHeight,maxHeight;
    float4 colorA,colorB; uint seed; float slopeMin,slopeMax,padding;
};
StructuredBuffer<DetailLayer> layers : register(t2);
RWStructuredBuffer<float4> table : register(u0);
uint MipOffset(uint mip) { return (16384u-(16384u>>(2*mip)))/3u; }
float PeriodicNoise(float2 p,uint cells,uint salt)
{
    p*=cells; int2 i=int2(floor(p)); float2 f=frac(p); f=f*f*(3-2*f);
    int mask=int(cells-1);
    return lerp(lerp(Random(i&mask,salt),Random((i+int2(1,0))&mask,salt),f.x),
        lerp(Random((i+int2(0,1))&mask,salt),Random((i+1)&mask,salt),f.x),f.y)*2-1;
}
[numthreads(64,1,1)]
void CSMain(uint3 id : SV_DispatchThreadID)
{
    uint side=64u>>detailMip,perLayer=side*side;
    if(id.x>=perLayer*detailCount) return;
    uint layer=id.x/perLayer,index=id.x%perLayer;
    uint2 pixel=uint2(index%side,index/side);
    uint address=layer*5461+MipOffset(detailMip)+index;
    if(detailMip>0)
    {
        uint source=layer*5461+MipOffset(detailMip-1)+(pixel.y*2)*(side*2)+pixel.x*2;
        table[address]=(table[source]+table[source+1]+table[source+side*2]+table[source+side*2+1])*.25;
        return;
    }
    DetailLayer entry=layers[layer]; float2 uv=(float2(pixel)+.5)/64;
    float broad=PeriodicNoise(uv,4,entry.seed),fine=PeriodicNoise(uv,32,entry.seed+1);
    float h=broad*.65+fine*.35,blend=saturate(h*.6+.5);
    if(entry.material==0)
    {
        // Isolated positive texel peaks become tall, thin blades after height
        // interpolation. Mips average them away instead of keeping distant fuzz.
        float blades=pow(saturate((Random(int2(pixel),entry.seed+3)-.88)/.12),.65);
        h=blades*.95+broad*.035;
        blend=saturate(.3+broad*.15+blades*.65);
    }
    else if(entry.material==1)
    {
        // Integer periods and periodic warps keep the curved ripples tileable.
        float phase=uv.x*10+.85*sin(uv.y*12.5663706+.5*sin(uv.x*6.2831853))
            +1.1*PeriodicNoise(uv,4,entry.seed+5)+1.4*PeriodicNoise(uv,2,entry.seed+9);
        float ripple=sin(phase*6.2831853);
        h=ripple*.65+fine*.35; blend=saturate(.5+ripple*.16+fine*.2);
    }
    else if(entry.material==2) { h=sign(h)*h*h; blend=saturate(.5+broad*.4+fine*.2); }
    else
    {
        float crack=1-smoothstep(.025,.13,abs(PeriodicNoise(uv,8,entry.seed+7)));
        h=h*.6-crack*.4; blend=saturate(.6+broad*.3-crack*.5);
    }
    table[address]=float4(clamp(h,-1,1),lerp(entry.colorA.rgb,entry.colorB.rgb,blend));
}
