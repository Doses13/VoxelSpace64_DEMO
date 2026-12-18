#include "Flora.hlsli"
#include "TerrainBiomes.hlsli"
Texture2D<float> heights[15] : register(t0);
Texture2D<float> water[15] : register(t16);
RWStructuredBuffer<Plant> plants : register(u0);
RWByteAddressBuffer arguments : register(u1);

// Fit the roots to the rendered terrain. Habitat tests stay on one fixed
// level, so the plant population doesn't change at every LOD transition.
[numthreads(8,8,1)]
void CSMain(uint3 id : SV_DispatchThreadID)
{
    // Each layer owns a disjoint set of meshes, one instance at most per
    // cell. This bounds every indirect command by Grid*Grid instances.
    static const float steps[5]={7,1.25,8,1.75,1.05};
    static const uint salts[5]={1433,2371,2917,2939,2963};
    uint layer=id.z;
    float spacing=steps[layer], range=min(limit,spacing*60);
    if(layer<2 && abs(origin.y-seaLevel-140)>140+range) return;
    int2 cell=int2(floor((origin.xz+offset)/spacing))+int2(id.xy)-int(Grid/2);
    uint salt=salts[layer];
    float2 p=PlantSite(cell,spacing,salt);
    float2 local=p-offset;
    if (distance(local,origin.xz)>range) return;

    uint lod=min(levelCount-1,spacing<2 ? 4u : 6u);
    float4 tile=levels[lod];
    int2 ij=int2(round((local-tile.xy)/tile.z));
    if(any(ij<1) || any(ij>=int(tile.w)-1)) return;
    float h=heights[lod].Load(int3(ij,0));
    float plane=water[lod].Load(int3(ij,0));
    float elevation=h-seaLevel;
    if(h<=plane-.42 || abs(h-origin.y)>range) return;
    float2 slope=float2(heights[lod].Load(int3(ij+int2(1,0),0))-heights[lod].Load(int3(ij-int2(1,0),0)),
                        heights[lod].Load(int3(ij+int2(0,1),0))-heights[lod].Load(int3(ij-int2(0,1),0)))/(2*tile.z);
    float cover=smoothstep(-.38,.32,Grove(p));
    Habitat b=Habitats(p,elevation,h-plane,length(slope),plane>seaLevel);
    if(h<=plane+.06 && (layer!=2 || b.inlet<.55)) return;
    float density=0;
    uint model=0;
    float choose=Random(cell,salt+4);
    if(layer==0)
    {
        if(plane>seaLevel || elevation<1.2)return;
        density=PalmDensity(cover,elevation)*(1-b.inlet-b.dry-b.ravine);
        model=choose<.43 ? 1 : 0;
    }
    else if(layer==1)
    {
        if(plane>seaLevel || elevation<2.8)return;
        float patch=smoothstep(.12,.52,Noise(p/6,391));
        density=patch*(.13+.68*cover)*Lowland(elevation)*(1-b.inlet-b.dry-b.ravine);
        model=2;
    }
    else if(layer==2)
    {
        float mangrove=b.inlet*.96;
        float canopy=(b.forest*.74+b.cloud*.82+b.ravine*.22)*(.28+.72*cover);
        float fern=(b.ravine*.69+b.cloud*.27+b.forest*.09)*cover;
        density=mangrove+canopy+fern;
        model=choose*density<mangrove ? 3 : choose*density<mangrove+canopy ? 4 : 5;
    }
    else if(layer==3)
    {
        float fern=b.ravine*.83+b.cloud*.68+b.inlet*.36+b.forest*.41;
        float broad=b.forest*.39+b.lake*.48+b.ravine*.62;
        density=(fern+broad)*cover*smoothstep(-.6,.4,Noise(p/12,2969));
        model=choose*(fern+broad)<fern ? 6 : 7;
    }
    else
    {
        float sedge=.90*b.lake+.23*b.ravine+.076*b.strand;
        float tussock=.81*b.dry+.18*b.summit+.07*b.cliff;
        density=(sedge+tussock)*smoothstep(-.32,.38,Noise(p/9,2981));
        model=choose*(sedge+tussock)<sedge ? 8 : 9;
    }
    density*=1-smoothstep(.32,layer>=3 ? 1.1 : .72,length(slope));
    if (Random(cell,salt+2)>=density) return;
    float dist=distance(float3(local.x,h,local.y),origin);
    if (dist>range*(.83+.17*Random(cell,salt+3))) return;

    uint fine=min(lod,uint(ceil(log2(max(1,dist/lodRadius)))));
    float4 nearTile=levels[fine];
    int2 uv=int2(round((local-nearTile.xy)/nearTile.z));
    if(any(uv<0) || any(uv>=int(nearTile.w))) return;
    float ground=heights[NonUniformResourceIndex(fine)].Load(int3(uv,0));
    if(ground<=water[NonUniformResourceIndex(fine)].Load(int3(uv,0))+(model==3 ? -.42 : .05)) return;

    Plant plant;
    plant.root=float3(local.x,ground,local.y);
    plant.scale=(layer==1 || layer>=3 ? .59 : .76)+.52*Random(cell,salt+5);
    if(model==9 && b.summit>.5) plant.scale*=.52;
    float angle=6.2831853*Random(cell,salt+6);
    sincos(angle,plant.rotation.y,plant.rotation.x);
    plant.tint=Random(cell,salt+7);
    plant.shade=.84+.26*Random(cell,salt+8);
    uint index;
    arguments.InterlockedAdd(16*model+4,1,index);
    plants[model*Grid*Grid+index]=plant;
}
