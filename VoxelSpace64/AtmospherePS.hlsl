#include "Clouds.hlsli"
#include "Water.hlsli"
#include "Planet.hlsli"
#include "Palette.hlsli"

cbuffer Atmosphere : register(b0)
{
    row_major float4x4 clipFromDelta,deltaFromClip,shadowMatrix;
    float3 eye; float time;
    float2 offset,viewport;
    float sea,shadowEnabled,lodRadius; uint levelCount;
    float3 lodOrigin; float distanceLimit;
    float4 levels[15];
    float3 Sun; float planetRadius;
    float3 Light; uint lighting;
    float CloudBase;
};
Texture2D<float4> scene : register(t0);
Texture2D<float> depths : register(t1);
Texture2D<float4> clouds : register(t2);
Texture2D<float> shadow : register(t3);
Texture2D<float> heights[15] : register(t4);
Texture2D<float2> clearances[15] : register(t19);
Texture2D<float> stages[15] : register(t34);
Texture2D<float4> treeCover : register(t49);
SamplerState wrapLinear : register(s0);
SamplerState clampLinear : register(s1);

float3 Unproject(float2 pixel,float depth)
{
    float2 ndc=pixel/viewport*float2(2,-2)+float2(-1,1);
    float4 pos=mul(float4(ndc,depth,1),deltaFromClip);
    return pos.xyz/pos.w;
}
float2 Weather(float2 p)
{
    return (p+offset-time*float2(14,6))/Period;
}
float GroundDrop(float2 p) { return PlanetDrop(p-eye.xz,planetRadius); }
float Day() { return smoothstep(.045,.49,Sun.y); }
float Twilight() { return smoothstep(-.225,-.018,Sun.y); }
float Sunshine() { return smoothstep(-.041,.06,Sun.y); }
// During twilight the dominant source changes hemispheres. Suppress the
// directional part briefly while the moon takes over from the low sun.
float Directional() { return smoothstep(.002,.082,abs(Sun.y+.21)); }
float Facing(float3 ray) { return saturate(dot(ray,Sun)); }
float3 Horizon(float3 ray)
{
    float sun=Facing(ray);
    float3 day=lerp(float3(.72,.89,.965),float3(1,.915,.765),sun*sun*sun);
    float3 dusk=lerp(float3(.815,.335,.49),float3(1,.56,.204),pow(sun,3));
    float3 night=lerp(float3(.083,.141,.241),float3(.52,.196,.36),smoothstep(-.26,-.08,Sun.y));
    return lerp(lerp(night,dusk,Twilight()),day,Day());
}
float3 SkyGradient(float3 ray,bool mirror)
{
    float h=max(0,ray.y),sun=Facing(ray);
    float3 horizon=Horizon(ray);
    float3 day=lerp(float3(.154,.792,.913),float3(.044,.237,.643),pow(h,.73));
    day=lerp(horizon,day,1-exp2(-h*10));
    float3 rose=lerp(float3(.67,.271,.492),float3(1,.365,.206),sun*sun);
    float3 dusk=lerp(horizon,rose,smoothstep(0,.195,h));
    dusk=lerp(dusk,lerp(float3(.239,.18,.407),float3(.682,.15,.346),sun*sun),smoothstep(.15,.5,h));
    dusk=lerp(dusk,float3(.068,.081,.232),smoothstep(.39,1,h));
    float3 night=lerp(horizon,float3(.019,.026,.098),1-exp2(-h*7));
    float3 sky=lerp(lerp(night,dusk,Twilight()),day,Day());
    // The sky disc and its atmospheric aureole are not part of the water
    // environment. Specular highlights have their own much narrower lobe.
    if(!mirror)
    {
        float radius=lerp(.081,.015,smoothstep(.02,.38,Sun.y));
        float disc=1-smoothstep(radius-.0015,radius+.0015,length(ray-Sun));
        sky+=float3(1,.54,.21)*(.12*pow(sun,15)+.14*pow(sun,100))*Twilight();
        float3 gold=lerp(float3(1,.726,.24),float3(1,.95,.59),smoothstep(0,.135,h));
        sky=lerp(sky,lerp(gold,float3(1,1,.93),Day()),disc*smoothstep(-.078,-.028,Sun.y));
        if(Sun.y<-.08 && ray.y>0)
        {
            float3 q=floor(ray*437);
            float3 n=frac(q*float3(.1031,.103,.0973));
            n+=dot(n,n.yzx+33.33);
            float star=smoothstep(.998,.99999,frac((n.x+n.y)*n.z))*smoothstep(.015,.25,h);
            float moon=saturate(-dot(ray,Sun));
            sky+=(1-smoothstep(-.26,-.08,Sun.y))*float3(.72,.826,1)*
                (.59*star+.22*pow(moon,320)+.85*smoothstep(.99975,.99982,moon));
        }
    }
    return sky;
}

// Distance through a spherical cloud shell. Keep small height differences
// separate from the planet radius to avoid cancellation near sea level.
float Shell(float3 p,float3 ray,float height)
{
    if(planetRadius<=0) return (height-p.y)/(abs(ray.y)<1.e-6 ? 1.e-6 : ray.y);
    float2 lateral=p.xz-eye.xz;
    float b=(planetRadius+p.y-sea)*ray.y+dot(lateral,ray.xz);
    float c=(height-p.y)*(2*planetRadius+height+p.y-2*sea)-dot(lateral,lateral);
    float det=b*b+c;
    if(det<0) return 1.e8;
    return c>=0 ? (b>0 ? c/(sqrt(det)+b) : sqrt(det)-b) : -b-sqrt(det);
}

float3 Sky(float3 p,float3 ray,bool mirror,out float clear)
{
    float sun=Facing(ray);
    float3 sky=SkyGradient(ray,mirror);
    float baseHeight=CloudBase+sea;
    float altitude=p.y+GroundDrop(p.xz);
    // Dissolve the repeating weather volume into distant haze. A low ray
    // through many identical cloud banks would otherwise black out the sun.
    float start=0,end=36000;
    clear=1;
    if(altitude<baseHeight)
    {
        if(ray.y<-.01) return sky;
        start=Shell(p,ray,baseHeight);
        end=min(end,Shell(p,ray,baseHeight+Cell*Layers));
    }
    else if(altitude>baseHeight+Cell*Layers)
    {
        if(ray.y>=0) return sky;
        start=Shell(p,ray,baseHeight+Cell*Layers);
        end=min(end,Shell(p,ray,baseHeight));
    }
    else end=min(end,Shell(p,ray,ray.y<0 ? baseHeight : baseHeight+Cell*Layers));
    if(end<=start || start<0) return sky;
    int steps=mirror?21:76;
    float stepSize=(end-start)/steps;
    float3 sum=0;
    float2 base=Weather(p.xz);
    float3 horizon=Horizon(ray);
    float3 dark=lerp(float3(.056,.073,.17),lerp(float3(.242,.103,.255),float3(.59,.143,.26),sun),Twilight());
    float3 bright=lerp(float3(.297,.365,.548),float3(1,.415,.243)+sun*float3(.11,.26,.086),Twilight());
    float3 low=lerp(dark,float3(.35,.49,.71),Day());
    float3 high=lerp(bright,float3(1,.982,.868),Day());
    float3 bounce=lerp(float3(.104,.048,.096),float3(.47,.4,.29),Day());
    [loop] for(int i=0;i<steps && clear>.018;i++)
    {
        float d=start+(i+.5)*stepSize;
        float altitudeAt=p.y+d*ray.y+GroundDrop(p.xz+d*ray.xz);
        float slice=clamp((altitudeAt-baseHeight)/Cell+.5,1,Layers-.001);
        float2 uv=CloudUV(base+d*ray.xz/Period,floor(slice));
        float4 vapor=clouds.SampleLevel(wrapLinear,uv,0);
        if(!mirror) vapor=lerp(vapor,clouds.SampleLevel(wrapLinear,uv+float2(0,1./(Layers+1)),0),frac(slice));
        if(vapor.a<.02) continue;
        float opacity=saturate(vapor.a*min(1,stepSize/96))*(1-smoothstep(20800,36000,d));
        float2 light=vapor.rg/vapor.a;
        float exposure=lerp(.23,saturate(.08+light.x*1.2),Directional());
        float3 color=lerp(low+bounce*light.y,high,exposure);
        color+=float3(1,.51,.23)*pow(sun,8)*.19*Twilight();
        color=lerp(color,horizon,smoothstep(5800,40000,d)*.8);
        sum+=clear*opacity*color;
        clear*=1-opacity;
    }
    float mass=1-clear;
    float3 bank=sum/max(mass,.001);
    float value=dot(bank,float3(.25,.6,.15));
    bank+=.55*(round(value*17)/17-value);
    clear=1-smoothstep(.065,.96,mass);
    return lerp(bank,sky,clear);
}

float CloudShadow(float3 p)
{
    float height=CloudBase+sea-p.y-GroundDrop(p.xz);
    float t=Shell(p,Light,CloudBase+sea);
    float2 projected=p.xz+t*Light.xz;
    return clouds.SampleLevel(wrapLinear,CloudUV(Weather(projected),0),0).r*
        smoothstep(0,250,height)*(1-smoothstep(20800,36000,t));
}
float PlantShadow(float3 p)
{
    if(!shadowEnabled) return 0;
    p.y+=GroundDrop(p.xz);
    float3 q=mul(float4(p,1),shadowMatrix).xyz;
    float edge=max(abs(q.x),abs(q.y));
    if(edge>=1 || q.z<.05 || q.z>=1) return 0;
    int2 texel=int2((q.xy*float2(.5,-.5)+.5)*2048);
    float shade=0;
    [unroll] for(int j=-1;j<=1;j++)
    [unroll] for(int i=-1;i<=1;i++)
        shade+=smoothstep(.13,.4,512*(shadow.Load(int3(texel+int2(i,j),0))-q.z));
    return shade*(1-smoothstep(.72,1,edge))/9;
}

// Recover the local surface normal at the same scale as the streamed geometry.
uint HeightLevel(float3 p)
{
    return min(levelCount-1,uint(ceil(log2(max(1,length(p-lodOrigin)/lodRadius)))));
}
float3 SurfaceNormal(float3 p)
{
    p.y+=GroundDrop(p.xz);
    uint lod=HeightLevel(p);
    float4 tile=levels[lod];
    float2 uv=((p.xz-tile.xy)/tile.z+.5)/tile.w;
    // Do not turn centimeter-scale detail stamps into glitter at grazing sun.
    float reach=max(.24,tile.z);
    float2 step=float2(reach/(tile.z*tile.w),0);
    float dx=heights[NonUniformResourceIndex(lod)].SampleLevel(clampLinear,uv+step,0)-
             heights[NonUniformResourceIndex(lod)].SampleLevel(clampLinear,uv-step,0);
    float dz=heights[NonUniformResourceIndex(lod)].SampleLevel(clampLinear,uv+step.yx,0)-
             heights[NonUniformResourceIndex(lod)].SampleLevel(clampLinear,uv-step.yx,0);
    float2 curvature=planetRadius>0 ? (p.xz-eye.xz)/planetRadius : 0;
    return normalize(float3(-dx/(2*reach)+curvature.x,1,-dz/(2*reach)+curvature.y));
}

float RidgeShadow(float3 p,float dist,bool specular)
{
    float3 dir=specular ? Sun : Light;
    float shade=0,d=max(1.2,dist*.003);
    // Use shorter steps on the path to the reflected solar disc so a thin
    // headland can interrupt highlights even when it lies outside the frame.
    [loop] for(int i=0;i<(specular?61:21) && d<min(distanceLimit,65000) && shade<1;i++)
    {
        float3 q=p+dir*d;
        q.y+=GroundDrop(q.xz);
        if(q.y<sea-.21 || q.y>8500) return q.y<sea-.21?1:shade;
        uint lod=HeightLevel(q);
        float4 tile=levels[lod];
        float2 uv=((q.xz-tile.xy)/tile.z+.5)/tile.w;
        if(any(uv<0) || any(uv>1)) break;
        float h=heights[NonUniformResourceIndex(lod)].SampleLevel(clampLinear,uv,0);
        // A ray below the overhang can still reach open sky.
        [branch] if(h>q.y && q.y>=sea && tile.z<=16)
        {
            float2 section=clearances[NonUniformResourceIndex(lod)].SampleLevel(clampLinear,uv,0);
            float floorHeight=sea+max(0,section.y);
            if(section.x>0 && q.y<floorHeight+section.x) h=floorHeight;
        }
        float bias=specular?.12:tile.z*.8;
        shade=max(shade,smoothstep(bias,bias+(specular?.28:.048*d+tile.z),h-q.y));
        d*=specular?1.206:1.70;
    }
    return shade;
}

float3 Haze(float3 color,float3 p,float3 ray,float distance)
{
    float h=max(0,(eye.y+p.y+GroundDrop(p.xz))*.5-sea);
    float density=.38+.62*exp2(-h/1180);
    float mist=1-exp2(-distance*density/8450);
    mist=max(mist,smoothstep(.78,1,distance/distanceLimit));
    float3 dusk=lerp(float3(.065,.084,.204),float3(.549,.222,.361),Twilight());
    float3 air=lerp(lerp(dusk,float3(.39,.699,.849),Day()),Horizon(ray),saturate(mist*1.24));
    air+=float3(.25,.11,.015)*pow(Facing(ray),5)*Twilight();
    return lerp(color,air,mist);
}

float3 SunColor()
{
    return lerp(float3(1,.41,.137),float3(1,.963,.885),smoothstep(.03,.54,Sun.y));
}
float3 LitGround(float3 surface,float shade,float diffuse)
{
    float direct=(1-shade)*Sunshine();
    float3 ambient=lerp(float3(.085,.138,.285),float3(.245,.203,.303),Twilight());
    ambient=lerp(ambient,float3(.455,.59,.724),Day());
    float3 skyLight=ambient*(1-.21*shade);
    float dusk=1-Day();
    float3 light=skyLight+direct*SunColor()*(float3(.90,.72,.50)*diffuse+float3(.16,.124,.07));
    float3 color=surface*light;
    // Roll off the brightest sunlit sand without flattening the highlights.
    float3 excess=max(color-.79,0);
    color=min(color,.79)+.21*(1-exp(-excess/.21));
    color+=lerp(float3(.013,.019,.061),float3(.013,.026,.056)*shade,Day());
    color+=float3(.067,.029,.023)*dusk*direct*Twilight();
    return color;
}

float3 Land(float3 surface,float3 p,float shade,bool plant)
{
    // Soft green bounce helps the understory retain leaf detail in deep shade.
    float3 bounce=surface*float3(.23,.29,.13)*shade*Day();
    return LitGround(surface,shade,plant ? .57 : saturate(dot(SurfaceNormal(p),Light)))+
        bounce*(plant ? 1 : .48);
}

// Rock bands follow the world, including through a camera chunk rebase.
// Slightly warped strata break up the vertical stretch of a column face.
float StoneNoise(float2 p)
{
    float2 f=frac(p); f=f*f*(3-2*f);
    uint2 a=asuint(int2(floor(p)));
    uint4 n=(a.x+uint4(0,1,0,1))*1597334677u+(a.y+uint4(0,0,1,1))*3812015801u;
    n=(n^(n>>16))*2246822519u;
    float4 h=float4(n>>8)*(1./16777216.);
    return lerp(lerp(h.x,h.y,f.x),lerp(h.z,h.w,f.x),f.y);
}
// Integrate local humidity over the distant scene. The volume uses
// world-space canopy, stream levels and the cached sun visibility. No
// camera-facing fog planes, history buffer or per-frame shadow refresh.
float3 HumidAir(float3 color,float3 ray,float distance,float cloud,uint lane)
{
    // All four pixels share the same ray, but each clips the scattered
    // light at its own depth. Keep the quad together across sky edges.
    float farthest=max(max(QuadReadLaneAt(distance,0),QuadReadLaneAt(distance,1)),
                       max(QuadReadLaneAt(distance,2),QuadReadLaneAt(distance,3)));
    if(farthest<.5 || eye.y<sea-2) return color;
    uint lod=min(5u,levelCount-1);
    float4 tile=levels[lod];
    float2 uv0=((eye.xz-tile.xy)/tile.z+.5)/tile.w;
    float ground=heights[lod].SampleLevel(clampLinear,uv0,0);
    float eyeHeight=eye.y-ground;
    if(eyeHeight>102 || (eye.y<sea+2 && ray.y<0)) return color;
    float range=min(61,farthest);
    float2 lead=float2(6.5/(tile.z*tile.w),0);
    float3 sunPos=mul(float4(eye,1),shadowMatrix).xyz;
    float3 sunStep=mul(float4(ray,0),shadowMatrix).xyz;
    float3 scatter=0;
    float transmission=1;
    float sunlit=smoothstep(.01,.29,Sun.y)*(1-cloud*.89);
    float forward=pow(Facing(ray),4);
    float3 warm=lerp(float3(1,.51,.22),float3(1,.954,.69),smoothstep(.03,.54,Sun.y));
    float3 ambient=lerp(float3(.036,.068,.132),float3(.205,.49,.46),Day());
    float2 projection=Sun.xz/max(.23,Sun.y);
    float2 drift=time*float2(.47,.29);
    // Interleave 16 quadratic samples across each 2x2 pixel quad.
    [loop] for(uint group=0;group<4;group++)
    {
        float t=(group*4+lane+.5)/16;
        float d=range*t*t;
        float ds=range*t/8;
        float3 p=eye+d*ray;
        float2 uv=((p.xz-tile.xy)/tile.z+.5)/tile.w;
        float bed=heights[lod].SampleLevel(clampLinear,uv,0);
        float stage=stages[lod].SampleLevel(clampLinear,uv,0);
        float y=max(0,p.y-max(bed,stage));
        float forest=treeCover.SampleLevel(clampLinear,uv,0).a;
        float canopy=smoothstep(.05,.48,forest)*(1-smoothstep(5,24,y));
        float spray=0;
        if(stage>sea+.3 && bed<stage+.55 && y<9)
        {
            float high=max(max(stages[lod].SampleLevel(clampLinear,uv+lead,0),
                               stages[lod].SampleLevel(clampLinear,uv-lead,0)),
                           max(stages[lod].SampleLevel(clampLinear,uv+lead.yx,0),
                               stages[lod].SampleLevel(clampLinear,uv-lead.yx,0)));
            spray=smoothstep(1.4,8,high-stage)*(1-smoothstep(.8,8,y));
        }
        float4 medium=0;
        if(canopy+spray>.001 && all(uv>0) && all(uv<1))
        {
            float2 world=p.xz+offset;
            float wisp=StoneNoise((world-drift)*.135+float2(.06,.17)*p.y);
            float billow=StoneNoise((world+drift*1.7)*.41+float2(.33,-.23)*(p.y-time*.68));
            float fog=canopy*(.014+.051*exp2(-y*.58))*(.18+1.5*wisp);
            float plume=spray*(.048+.33*wisp*billow);
            float visible=0;
            if(shadowEnabled && canopy>.01 && sunlit>0)
            {
                // Integrate between actual leaf shadows to expose beams.
                [unroll] for(int k=-1;k<=1;k++)
                {
                    float3 q=sunPos+sunStep*(d+ds*k/3);
                    float2 tex=q.xy*float2(.5,-.5)+.5;
                    // A load outside the cached tile returns zero, which
                    // would otherwise count as a fully sunlit opening.
                    float shadowZ=shadow.Load(int3(clamp(int2(tex*2048),0,2047),0));
                    float edge=max(abs(q.x),abs(q.y));
                    float valid=(1-smoothstep(.90,1,edge))*step(0,q.z)*step(q.z,1);
                    visible+=valid*smoothstep(-.0007,.0001,q.z-shadowZ)/3;
                }
            }
            // Project gaps in the high leaves along the sun. This models
            // partial transmission through the opaque 32 px leaf cutouts.
            float2 aperture=world-projection*p.y;
            float holes=StoneNoise(aperture*.245)+.24*StoneNoise(aperture*.71);
            float filtered=smoothstep(.76,1.06,holes)*.42;
            float beam=lerp(filtered,1,visible)*sunlit*(1.24+4.15*forward);
            // Keep the contrast between gaps and shade in thin air.
            float3 tint=ambient+warm*beam;
            float3 spindrift=lerp(float3(.08,.15,.25),float3(.73,.94,1),Day());
            tint=lerp(tint,spindrift,saturate(plume/max(.0001,plume+fog)));
            medium=float4(tint,fog+plume);
        }
        [unroll] for(uint k=0;k<4;k++)
        {
            float4 sampleAir=QuadReadLaneAt(medium,k);
            float u=(group*4+k)/16.;
            float segment=clamp(distance-range*u*u,0,range*(2*u+1./16)/16);
            float extinction=1-exp2(-sampleAir.w*segment);
            scatter+=transmission*extinction*sampleAir.rgb;
            transmission*=1-extinction;
        }
    }
    // Forward scattering can amplify a gap over fivefold. Roll off only
    // the accumulated light, leaving the surface and faint shafts intact.
    float3 surface=color*transmission;
    float3 room=max(0,1-surface);
    float3 knee=min(.14,room*.4);
    float3 width=max(.001,min(room-knee,float3(.50,.48,.38)));
    float3 excess=max(0,scatter-knee);
    scatter=min(scatter,knee)+width*(1-exp(-excess/width));
    return lerp(color,surface+scatter,1-smoothstep(64,102,eyeHeight));
}

float3 LayerRock(float3 p,float shade,float4 surface)
{
    float3 q=p;
    q.y+=GroundDrop(p.xz);
    uint lod=HeightLevel(q);
    float4 tile=levels[lod];
    float2 uv=((q.xz-tile.xy)/tile.z+.5)/tile.w;
    float y=q.y-sea;
    float2 world=q.xz+offset;
    float crack=StoneNoise(world*.086);
    float fault=StoneNoise(world*.014);
    float band=y+fault*13+crack*1.6;
    float grain=StoneNoise(float2(dot(world,float2(.61,.78)),y)*.96);
    float seam=StoneNoise(float2(band*.32,fault*4));
    float3 stone=lerp(float3(.29,.265,.31),float3(.79,.66,.51),
                      saturate(.13+.4*fault+.36*seam+.22*grain));
    stone*=.66+.38*crack+.16*grain;
    stone*=.77+.23*smoothstep(.01,.16,frac(band*.24));
    stone*=.55+.45*smoothstep(1,8,y+grain);
    // Pale beds and hanging moss on the fractured walls of the inland stacks.
    float ledge=StoneNoise(float2(band/29,fault*6));
    float vine=StoneNoise(world/17);
    float moss=smoothstep(.655,.91,.54*ledge+.27*vine+.15*crack+.16*grain);
    stone*=.88+.39*ledge;
    stone=lerp(stone,float3(.17,.40,.084)*(.66+.74*vine),moss);
    [branch] if(surface.a<.9863)
    {
        float2 step=float2(max(1,2/tile.z)/tile.w,0);
        float dx=clearances[NonUniformResourceIndex(lod)].SampleLevel(clampLinear,uv+step,0).y-
                 clearances[NonUniformResourceIndex(lod)].SampleLevel(clampLinear,uv-step,0).y;
        float dz=clearances[NonUniformResourceIndex(lod)].SampleLevel(clampLinear,uv+step.yx,0).y-
                 clearances[NonUniformResourceIndex(lod)].SampleLevel(clampLinear,uv-step.yx,0).y;
        float3 normal=normalize(float3(-dx,2*max(2,tile.z),-dz));
        float3 turf=lerp(float3(.12,.42,.08),float3(.57,.78,.105),crack);
        return LitGround(lerp(stone,turf,smoothstep(.41,.74,normal.y)),shade,saturate(dot(normal,Light)));
    }
    [branch] if(surface.a<.9902)
    {
        // Scattered sky and turquoise light returned from the lagoon.
        float2 step=float2(max(1,1.7/tile.z)/tile.w,0);
        float2 sx=clearances[NonUniformResourceIndex(lod)].SampleLevel(clampLinear,uv+step,0)-
                 clearances[NonUniformResourceIndex(lod)].SampleLevel(clampLinear,uv-step,0);
        float2 sz=clearances[NonUniformResourceIndex(lod)].SampleLevel(clampLinear,uv+step.yx,0)-
                 clearances[NonUniformResourceIndex(lod)].SampleLevel(clampLinear,uv-step.yx,0);
        float dx=sx.x+sx.y,dz=sz.x+sz.y;
        float3 normal=normalize(float3(dx,-2*max(1.7,tile.z),dz));
        float bounce=saturate(.3-.6*normal.y+.14*crack);
        float3 indirect=stone*float3(.24,.31,.40)+bounce*float3(.008,.078,.088)*exp(-.016*max(y,0));
        return indirect*(.19+.81*Day())+stone*SunColor()*.65*saturate(dot(normal,Light))*Sunshine()*(1-shade);
    }
    float3 normal=SurfaceNormal(p);
    float cover=smoothstep(.31,.73,normal.y)*smoothstep(8,42,y);
    return LitGround(lerp(stone,surface.rgb,cover),shade,saturate(dot(normal,Light)));
}


// Trace the captured reverse-Z buffer for islands and trees, then fall back
// to the sky. The separate sunlight test also sees offscreen ridges.
float4 Reflection(float3 delta,float3 reflected,float dist)
{
    float4 start=mul(float4(delta,1),clipFromDelta);
    float4 step=mul(float4(reflected*dist,0),clipFromDelta);
    [loop] for(int i=1;i<=18;i++)
    {
        float a=i/18.08;
        float t=(start.w/max(step.w,.06*start.w))*(1/((1-a)*(1-a))-1);
        float4 clip=start+t*step;
        float2 uv=clip.xy/clip.w*float2(.5,-.5)+.5;
        if(clip.w<=0 || any(uv<0) || any(uv>=1)) break;
        int3 hit=int3(uv*viewport,0);
        float z=depths.Load(hit);
        if(z>clip.z/clip.w && z>0)
        {
            float4 object=scene.Load(hit);
            if(object.a>.983 && z<start.z/start.w*1.02)
            {
                float3 onLand=Unproject(float2(hit.xy)+.5,z);
                float3 p=eye+onLand;
                float3 color=object.a<.994 ? LayerRock(p,CloudShadow(p)*.79,object) : Land(object.rgb,p,CloudShadow(p)*.79,object.a<.999);
                color=Haze(color,p,normalize(onLand),length(onLand));
                float fade=smoothstep(0,.055,min(min(uv.x,1-uv.x),min(uv.y,1-uv.y)));
                return float4(color,fade);
            }
        }
    }
    return 0;
}

// The stream stage is generated alongside the bed. Read its gradient
// in metres per metre so cascades remain white across LOD changes.
float2 Current(float3 p,out float impact)
{
    uint lod=HeightLevel(p);
    float4 tile=levels[lod];
    float2 uv=((p.xz-tile.xy)/tile.z+.5)/tile.w;
    float reach=max(.48,tile.z);
    float2 d=float2(reach/(tile.z*tile.w),0);
    float dx=stages[NonUniformResourceIndex(lod)].SampleLevel(clampLinear,uv+d,0)-
             stages[NonUniformResourceIndex(lod)].SampleLevel(clampLinear,uv-d,0);
    float dz=stages[NonUniformResourceIndex(lod)].SampleLevel(clampLinear,uv+d.yx,0)-
             stages[NonUniformResourceIndex(lod)].SampleLevel(clampLinear,uv-d.yx,0);
    float2 r=float2(4.6/(tile.z*tile.w),0);
    float high=max(max(stages[NonUniformResourceIndex(lod)].SampleLevel(clampLinear,uv+r,0),
                       stages[NonUniformResourceIndex(lod)].SampleLevel(clampLinear,uv-r,0)),
                   max(stages[NonUniformResourceIndex(lod)].SampleLevel(clampLinear,uv+r.yx,0),
                       stages[NonUniformResourceIndex(lod)].SampleLevel(clampLinear,uv-r.yx,0)));
    impact=smoothstep(1.6,9,high-p.y-GroundDrop(p.xz));
    return -float2(dx,dz)/(2*reach);
}

float Surf(float2 world,float depth,float crest)
{
    // Two scrolling noise textures tear the breaker into irregular lace.
    // Depth contours make the wash bend around the actual coastline.
    float2 uv=floor(world*13)/13;
    float wash=time*.37;
    float broad=StoneNoise(uv*.45+float2(-wash,wash*.39));
    float fine=StoneNoise(uv*2.5+float2(wash,-wash*.93));
    float phase=depth*2.28+time*.24+crest*.055+.12*broad+.06*fine;
    float front=abs(frac(phase)-.5);
    float breaker=1-smoothstep(.036,.106,front);
    float lace=1-smoothstep(.025,.105,abs(.54-fine*.68-broad*.32));
    float edge=1-smoothstep(.012,.083,depth+.076*crest-.047*broad+.038*fine);
    return saturate(edge+(breaker*(.43+.74*fine)+.76*lace*(1-smoothstep(.10,.37,front)))*
        (1-smoothstep(.18,.94,depth)));
}

// Carry the thin leading edge of a wave up the damp beach in shading
// only. Both sides evaluate the same signed depth and moving wave front.
float3 Swash(float3 color,float3 p,float depth,float dist,float shade)
{
    if(abs(depth)>.23 || dist>225) return color;
    float2 world=p.xz+offset;
    float curl=StoneNoise(world*.37+time*.27);
    float wash=.021+.014*sin(time*1.62+curl*3.7)+.012*sin(time*.94+dot(world,float2(.14726,.07363)));
    float edge=depth+wash;
    float water=smoothstep(-.012,.014,edge);
    float bubbles=StoneNoise(world*2.23+time*.84);
    float froth=(1-smoothstep(.004,.024,abs(edge)))*(.47+.53*bubbles);
    float3 light=lerp(float3(.35,.48,.62),float3(.98,1,.94),Day())*(1-.32*shade);
    float3 swash=lerp(color*.81,float3(.57,.92,.88)*light,water);
    swash=lerp(swash,light,froth);
    float blend=(1-smoothstep(.01,.083,depth))*smoothstep(-.036,-.005,edge);
    return lerp(color,swash,blend*(1-smoothstep(90,225,dist)));
}

float3 Cascade(float3 p,float2 flow,float grade,float3 stream,float shade)
{
    float2 world=p.xz+offset;
    float height=p.y+GroundDrop(p.xz)-sea;
    // Use a fixed projection on vertical sheets so neighbouring strips
    // share their streaks even when the direction changes across the lip.
    float x=dot(world,float2(.814,.581));
    float v=height+time*13;
    float strands=StoneNoise(float2(x*2.4,v*.23));
    float veil=StoneNoise(float2(x*.77,v*.11));
    float drops=StoneNoise(float2(x*6,height*1.5+time*17));
    float froth=saturate(.15+.73*strands+.74*veil+.35*drops-.34);
    float3 white=lerp(float3(.09,.49,.55),float3(.94,1,.99),froth);
    white*=lerp(float3(.12,.19,.31),float3(.98,1,1),Day())*(1-.34*shade);
    float streak=StoneNoise((world-flow*time*2.35)*1.2);
    stream=lerp(stream,white,smoothstep(.63,.93,streak)*smoothstep(.025,.18,grade)*.58);
    return lerp(stream,white,smoothstep(.35,1.55,grade));
}

float3 Water(float3 bed,float depth,float3 p,float3 ray,float dist,float2 screen,float shade,float cloud,float plant)
{
    float scale=max(1,round(viewport.y/420));
    float2 block=float2(3,1)*scale;
    float2 pixel=(floor(screen/block)+.5)*block;
    float3 view=normalize(Unproject(pixel,.5));
    float3 samplePos=eye+dist*view;
    float3 phase=WavePhase(samplePos.xz,time);
    float crest=dot(sin(phase),float3(.57,.26,.17));
    float3 hash=frac(float3(pixel.xyx)*.1031);
    hash+=dot(hash,hash.yzx+33.33);
    float ripple=frac((hash.x+hash.y)*hash.z)-.5;
    float amplitude=(p.y+GroundDrop(p.xz)>sea+.5?.53:1)*smoothstep(0,.7,depth);
    float2 slope=float2(dot(cos(phase),float3(.034,-.009,.021)),dot(cos(phase),float3(.019,.036,.009)));
    float near=1-smoothstep(100,1400,dist);
    float roll=sin(dot(samplePos.xz,float2(.046,.077))-time*.91);
    slope=amplitude*(lerp(float2(.002,.004)*roll,slope*.70,near)
        +float2(.017,.032)*ripple*(.12+.88*near));
    float2 up=planetRadius>0 ? (p.xz-eye.xz)/planetRadius : 0;
    float3 reflected=reflect(view,normalize(float3(up.x-slope.x,1,up.y-slope.y)));
    reflected.y=abs(reflected.y);
    float4 hit=Reflection(samplePos-eye,reflected,dist);
    float clear;
    float3 mirror=lerp(Sky(samplePos,reflected,true,clear),hit.rgb*.83,hit.a);
    float grazing=saturate(1+ray.y);
    float fresnel=.12+.40*pow(grazing,3.2);
    float3 water=bed*float3(.92,1.17,1.23)+float3(.004,.06,.125);
    water*=1+(.085*crest+.071*ripple)*amplitude*near;
    bool inland=p.y+GroundDrop(p.xz)>sea+.42;
    float foam=.63*(1-smoothstep(.015,.083,depth+.078*crest+.067*ripple));
    foam=max(foam,.59*step(.89,crest+ripple*.44)*(1-smoothstep(.5,2.6,depth)))*near;
    if(!inland && depth<1 && near>0)
        foam=max(foam,Surf(p.xz+offset,depth,crest)*near);
    foam=max(foam,.25*(1-smoothstep(.02,.24,depth)));
    water=lerp(water,float3(.89,1,.96),foam);
    float3 tint=lerp(float3(.12,.155,.24),float3(.32,.554,.589),Twilight());
    water*=lerp(tint,1,Day())*lerp(1,float3(.52,.71,.82),shade);
    water=lerp(water,mirror,(fresnel*lerp(.68,1,Day())+.19*hit.a)*smoothstep(0,.65,depth));

    // Sub-degree core, short horizontal strokes. Shadows gate the direct
    // reflection, not just the color of the water below it.
    float angle=length(reflected-Sun);
    float width=lerp(.026,.013,Day());
    float glint=1-smoothstep(width*.55,width,angle);
    glint+=.16*(1-smoothstep(width*.75,width*1.96,angle));
    if(glint>0 && Sun.y>-.01 && hit.a<1)
    {
        float transmission=(1-hit.a)*clear*(1-cloud)*(1-plant)*(1-RidgeShadow(p,dist,true));
        water+=glint*transmission*float3(1,.80,.29)*smoothstep(-.01,.027,Sun.y);
    }
    if(inland && dist<2000)
    {
        float impact;
        float2 current=Current(p,impact);
        float grade=length(current);
        if(grade>.02) water=Cascade(p,current/grade,grade,water,shade);
        if(impact>0)
        {
            float foam=StoneNoise((p.xz+offset)*2.66+time*1.41);
            float3 churning=float3(.74,.95,.97)*(.74+.34*foam)*(.2+.8*Day())*(1-.53*shade);
            water=lerp(water,churning,(1-smoothstep(.4,1.4,grade))*impact*(.31+.67*foam));
        }
    }
    return inland ? water : Swash(water,p,depth,dist,shade);
}

float4 PSMain(float4 screen:SV_POSITION):SV_TARGET
{
    int3 texel=int3(screen.xy,0);
    float depth=depths.Load(texel);
    float4 surface=scene.Load(texel);
    float3 color=surface.rgb;
    float airDistance=61,airCloud=0;
    if(lighting && depth==0)
    {
        float pixel=max(1,round(viewport.y/360));
        float2 uv=(floor(screen.xy/pixel)+.5)*pixel;
        float clear;
        float3 ray=normalize(Unproject(uv,.5));
        color=Sky(eye,ray,false,clear);
        airCloud=CloudShadow(eye);
    }
    else if(lighting)
    {
        float3 delta=Unproject(screen.xy,depth);
        float dist=length(delta);
        float3 p=eye+delta,ray=delta/dist;
        float cloud=CloudShadow(p);
        float plant=PlantShadow(p);
        float occlusion=max(plant,RidgeShadow(p,dist,false));
        float shade=(1-(1-.79*cloud)*(1-occlusion))*Directional();
        if(surface.a<.983)
        {
            float waterDepth=surface.a*255/40;
            color=Water(color,waterDepth*waterDepth,p,ray,dist,screen.xy,shade,cloud,plant);
        }
        else if(surface.a<.994) color=LayerRock(p,shade,surface);
        else
        {
            color=Land(color,p,shade,surface.a<.999);
            if(surface.a>.999 && dist<225)
                color=Swash(color,p,sea-p.y-GroundDrop(p.xz),dist,shade);
        }
        airCloud=cloud;
        airDistance=dist;
        color=Haze(color,p,ray,dist);
    }
    if(lighting)
    {
        uint2 pixel=uint2(screen.xy);
        float3 direction=normalize(Unproject(float2(pixel & ~1u)+1,.5));
        color=HumidAir(color,direction,airDistance,airCloud,(pixel.x&1)+2*(pixel.y&1));
    }
    return float4(DisplayColor(color,uint2(screen.xy)),1);
}
