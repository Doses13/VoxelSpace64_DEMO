#include "Flora.hlsli"
#include "Planet.hlsli"
StructuredBuffer<Plant> plants : register(t1);
struct Output { float4 position:SV_POSITION; float2 uv:TEXCOORD; float4 color:COLOR; };
Output VSMain(float3 pos:POSITION, float2 uv:TEXCOORD, float3 data:COLOR, float2 bend:BEND, uint instance:SV_InstanceID)
{
    Plant plant=plants[uint(data.x)*Grid*Grid+instance];
    float2 r=plant.rotation;
    float2 rotate=float2(r.x*pos.x-r.y*pos.z,r.y*pos.x+r.x*pos.z);
    // World-anchored gusts travel through the grove. Joint displacement
    // is shared by stem and attached foliage even when a frond hangs down.
    float phase=dot(plant.root.xz+offset,float2(.084,.042));
    float gust=sin(windTime*1.03-phase)+.41*sin(windTime*1.82-.61*phase+plant.tint);
    float h=max(0,bend.x);
    float sway=gust*h*(.009+.0013*h);
    float wave=windTime*(2.7+plant.tint)-phase+data.z*3;
    float flutter=bend.y*(sin(wave)+.36*sin(1.79*wave+uv.x));
    rotate+=float2(.88,.47)*(sway+.57*flutter);
    pos.y+=flutter*.67;
    Output o;
    float3 vertex=plant.root+plant.scale*float3(rotate.x,pos.y,rotate.y);
    vertex.y-=PlanetDrop(vertex.xz-cameraXZ,planetRadius);
    o.position=mul(float4(vertex,1),wvp);
    o.uv=uv;
    float2 facing=float2(cos(data.z),sin(data.z));
    float sun=dot(light.xz,facing*r.x+float2(-facing.y,facing.x)*r.y);
    o.color.rgb=data.y*plant.shade*lerp(float3(.87,1,1.10),float3(1.13,1,.82),plant.tint);
    o.color.rgb*=lerp(float3(.75,.84,.98),float3(1.16,1.12,.95),.5+.5*sun);
    if(uv.x>=1./12 && uv.x<2./12) o.color.rgb*=float3(.68,.98,.78);
    o.color.a=1-lighting/255; // Skip the ground normal beneath this plant.
    return o;
}
