#include "Clouds.hlsli"
RWStructuredBuffer<float> field : register(u0);

float Hash(int3 p,int cells)
{
    uint2 xy=uint2((p.xy+cells)%cells);
    uint h=xy.x*1973u+xy.y*9277u+uint(p.z)*26699u+7193;
    h=(h^(h>>16))*0x7feb352du;
    h=(h^(h>>15))*0x846ca68bu;
    return (h^(h>>16))*(2./4294967296.)-1;
}
float Noise(float3 p,int cells)
{
    p*=cells;
    int3 q=int3(floor(p));
    float3 f=frac(p);
    f=f*f*(3-2*f);
    float2 z;
    [unroll] for(int i=0;i<2;i++)
    {
        int3 b=q+int3(0,0,i);
        z[i]=lerp(lerp(Hash(b,cells),Hash(b+int3(1,0,0),cells),f.x),
                  lerp(Hash(b+int3(0,1,0),cells),Hash(b+int3(1,1,0),cells),f.x),f.y);
    }
    return lerp(z.x,z.y,f.z);
}

[numthreads(8,8,1)]
void CSMain(uint3 id:SV_DispatchThreadID)
{
    if(id.y>=Rows) return;
    float h=(id.z+.5)/Layers;
    float3 p=(float3(id)+float3(.5,-.5,.5))/CloudSide;
    // Broad weather systems with a common condensation level and rising
    // crowns. Higher frequencies erode the perimeter of each mass.
    float cover=Noise(float3(p.xy,.511),6);
    p.xy+=float2(.017,.008)*h;
    float shape=cover*.53+.41*Noise(p,12)+.22*Noise(p,27)+
        .115*Noise(p,57)+.065*Noise(p,122)+.034*Noise(p,202);
    float edge=.83*pow(h,1.64)+.85*(1-smoothstep(.01,.20,h));
    field[CloudIndex(id)]=saturate((shape+.012-edge)*6);
}
