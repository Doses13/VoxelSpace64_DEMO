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
};
Texture2D<float4> scene : register(t0);
Texture2D<float> depths : register(t1);
Texture2D<float4> clouds : register(t2);
Texture2D<float> shadow : register(t3);
Texture2D<float> heights[15] : register(t4);
Texture2D<float> clearances[15] : register(t19);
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
            float gap=clearances[NonUniformResourceIndex(lod)].SampleLevel(clampLinear,uv,0);
            if(gap>0 && q.y<sea+gap) h=sea;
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
float3 Land(float3 surface,float3 p,float shade,bool plant)
{
    float diffuse=plant ? .57 : saturate(dot(SurfaceNormal(p),Light));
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
float3 CoastalRock(float3 p,float shade,float4 surface)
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
    [branch] if(surface.a<.9902)
    {
        // Scattered sky and turquoise light returned from the lagoon.
        float2 step=float2(max(1,1.7/tile.z)/tile.w,0);
        float dx=clearances[NonUniformResourceIndex(lod)].SampleLevel(clampLinear,uv+step,0)-
                 clearances[NonUniformResourceIndex(lod)].SampleLevel(clampLinear,uv-step,0);
        float dz=clearances[NonUniformResourceIndex(lod)].SampleLevel(clampLinear,uv+step.yx,0)-
                 clearances[NonUniformResourceIndex(lod)].SampleLevel(clampLinear,uv-step.yx,0);
        float3 normal=normalize(float3(dx,-2*max(1.7,tile.z),dz));
        float bounce=saturate(.3-.6*normal.y+.14*crack);
        float3 indirect=stone*float3(.16,.215,.31)+bounce*float3(.008,.078,.088)*exp(-.016*max(y,0));
        return indirect*(.19+.81*Day())+stone*SunColor()*.65*saturate(dot(normal,Light))*Sunshine()*(1-shade);
    }
    float3 normal=SurfaceNormal(p);
    float cover=smoothstep(.46,.82,normal.y)*smoothstep(8,42,y);
    return Land(lerp(stone,surface.rgb,cover),p,shade,false);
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
                float3 color=object.a<.994 ? CoastalRock(p,CloudShadow(p)*.79,object) : Land(object.rgb,p,CloudShadow(p)*.79,object.a<.999);
                color=Haze(color,p,normalize(onLand),length(onLand));
                float fade=smoothstep(0,.055,min(min(uv.x,1-uv.x),min(uv.y,1-uv.y)));
                return float4(color,fade);
            }
        }
    }
    return 0;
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
    float foam=1-smoothstep(.08,.18,depth+.08*crest+.07*ripple);
    foam=max(foam,.59*step(.89,crest+ripple*.44)*(1-smoothstep(.5,2.6,depth)))*near;
    foam=max(foam,.75*(1-smoothstep(.02,.47,depth)));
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
    return water;
}

float4 PSMain(float4 screen:SV_POSITION):SV_TARGET
{
    int3 texel=int3(screen.xy,0);
    float depth=depths.Load(texel);
    float4 surface=scene.Load(texel);
    float3 color=surface.rgb;
    if(lighting && depth==0)
    {
        float pixel=max(1,round(viewport.y/360));
        float2 uv=(floor(screen.xy/pixel)+.5)*pixel;
        float clear;
        color=Sky(eye,normalize(Unproject(uv,.5)),false,clear);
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
        else if(surface.a<.994) color=CoastalRock(p,shade,surface);
        else color=Land(color,p,shade,surface.a<.999);
        color=Haze(color,p,ray,dist);
    }
    return float4(DisplayColor(color,uint2(screen.xy)),1);
}
