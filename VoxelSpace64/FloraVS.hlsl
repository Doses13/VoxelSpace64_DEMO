#include "Flora.hlsli"
#include "Planet.hlsli"
StructuredBuffer<Plant> plants : register(t1);
StructuredBuffer<DrawRef> refs : register(t3);
struct Output { float4 position:SV_POSITION; float2 uv:TEXCOORD; float4 color:COLOR; nointerpolation float fade:TEXCOORD1; nointerpolation float2 pose:TEXCOORD2; };
Output VSMain(float3 pos:POSITION, float2 uv:TEXCOORD, float3 data:COLOR, float2 bend:BEND, uint instance:SV_InstanceID)
{
    DrawRef item=refs[DrawBase(uint(data.x))+instance];
    Plant plant=plants[item.slot];
    float2 r=plant.rotation;
    Output o=(Output)0;
    o.fade=item.fade;
    if(data.x>=33)
    {
        // Move continuously between the two nearest capture orientations.
        float3 center=plant.root+float3(0,pos.z*plant.scale,0);
        center.xz+=r*(bend.x*plant.scale);
        // Retain the per-site lean of the mature hardwood crown.
        if(data.z==4) center.xz+=plant.scale*float2(1.29*(plant.tint-.5),1.56*(plant.shade-1));
        float3 eye=float3(cameraXZ.x,eyeY,cameraXZ.y)-center;
        float2 local=float2(dot(eye.xz,r),dot(eye.xz,float2(-r.y,r.x)));
        const float step=6.2831853/12;
        float yaw=dot(local,local)<.0001 ? 0 : atan2(local.x,-local.y)/step;
        float tilt=clamp(atan2(eye.y,length(local))/step,-1.,3.);
        float2 angle=float2(yaw,tilt);
        float2 pose=floor(angle)+smoothstep(.28,.72,frac(angle));
        o.pose=float2(pose.x+12,pose.y+1+uv.y*5);
        float s,c,st,ct;
        sincos(pose.x*step,s,c);
        sincos(pose.y*step,st,ct);
        float2 axis=c*r+s*float2(-r.y,r.x);
        float3 right=float3(axis.x,0,axis.y);
        float3 up=float3(-axis.y*st,ct,axis.x*st);
        float3 cardVertex=center+(right*pos.x+up*pos.y)*(uv.x*plant.scale);
        cardVertex.y-=PlanetDrop(cardVertex.xz-cameraXZ,planetRadius);
        o.position=mul(float4(cardVertex,1),wvp);
        float2 corner=float2(pos.x,-pos.y)*.5+.5;
        // u>1 tags the separate sheet. Inset by half a texel.
        o.uv=float2(1,0)+(corner*63+.5)/64;
        float3 tint=lerp(float3(.87,1,1.10),float3(1.13,1,.82),plant.tint);
        if(data.z<=1) tint*=lerp(float3(.38,.85,.85),float3(1,1.2,.61),plant.tint);
        if(data.z==3 || data.z==4 || data.z==10 || data.z==22)
            tint*=lerp(float3(.49,.91,1.04),float3(1.11,1.13,.75),plant.tint);
        o.color=float4(tint*plant.shade*float3(.96,.98,.965),1-lighting/255);
        return o;
    }
    if(data.x==19)
    {
        // A staggered ballistic arc per droplet. The emitter points
        // downstream, with a rotating lateral spread about that axis.
        float phase=plant.tint+data.z;
        float life=.59+.28*sin(phase*7);
        float age=frac(weatherTime/life+phase*3.57);
        float t=life*age;
        float2 drift=r*(1.9+1.4*sin(phase*4))+float2(-r.y,r.x)*(2.7*cos(phase));
        float2 right=cameraXZ-plant.root.xz;
        right=float2(right.y,-right.x)/max(.01,length(right));
        float size=.065*plant.scale*(1-age*age);
        float3 p=plant.root+float3(drift.x*t,4.905*t*(life-t),drift.y*t);
        p.xz+=right*size*pos.x;
        p.y+=pos.y*size*1.42-PlanetDrop(p.xz-cameraXZ,planetRadius);
        o.position=mul(float4(p,1),wvp);
        o.uv=uv;
        o.color=float4(.77,.97,1,1-lighting/255);
        return o;
    }
    bool stone=data.x==11 || data.x==28 || data.x==29;
    if(stone)
    {
        // Deform the whole outcrop, including the leaves on its rim.
        pos.z*=.72+.64*frac(plant.tint*5.73);
        pos.y*=.66+.54*frac(plant.tint*12.2);
        pos.x+=pos.z*(plant.tint-.5)*.67;
        bend.y*=.09;
    }
    if(data.x==30) bend.y*=.38;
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
    // Vary the flare and lean of each tree without separating its joints.
    if(data.x==4 || data.x==17)
    {
        float bendHeight=saturate((pos.y-.4)/6);
        rotate+=bendHeight*bendHeight*float2(1.29*(plant.tint-.5),1.56*(plant.shade-1));
    }
    pos.y+=dot(rotate,plant.grade);
    float3 vertex=plant.root+plant.scale*float3(rotate.x,pos.y,rotate.y);
    // The strongest contact wins. A short history follows the walker
    // around corners and lets the leaves settle back over the trail.
    uint material=uint(uv.x*21);
    bool flexible=!stone && data.x!=31 && data.x!=32 && material!=0 && material!=10 &&
        !(material==4 && (data.x==20 || data.x==22));
    [branch] if(contact[0].w>0 && flexible && distance(vertex,contact[0].xyz)<8)
    {
        float2 push=0;
        float best=0;
        [loop] for(uint j=0;j<=uint(motion.x);++j)
        {
            float3 d=vertex-contact[j].xyz;
            d.y-=clamp(d.y,.18,contact[j].w);
            float age=j==0 ? 0 : motion.y+.07*(j-1);
            float strength=(1-smoothstep(.23,.95,length(d)))*(1-smoothstep(0,.71,age));
            if(strength>best)
            {
                best=strength;
                push=d.xz/max(length(d.xz),.09)*strength;
            }
        }
        float flex=material==1 || material==11 ? .38 : .62;
        float anchor=smoothstep(.015,.42,abs(pos.y)*plant.scale);
        vertex.xz+=push*flex*anchor;
        vertex.y-=length(push)*anchor*min(.22,abs(pos.y)*.42);
    }
    vertex.y-=PlanetDrop(vertex.xz-cameraXZ,planetRadius);
    o.position=mul(float4(vertex,1),wvp);
    o.uv=uv;
    float2 facing=float2(cos(data.z),sin(data.z));
    float sun=dot(light.xz,facing*r.x+float2(-facing.y,facing.x)*r.y);
    o.color.rgb=data.y*plant.shade*lerp(float3(.87,1,1.10),float3(1.13,1,.82),plant.tint);
    o.color.rgb*=lerp(float3(.75,.84,.98),float3(1.16,1.12,.95),.5+.5*sun);
    uint tile=uint(uv.x*21);
    if(tile==1)
    {
        float leaf=saturate(plant.tint+.24*sin(data.z*4.83+plant.tint));
        o.color.rgb*=lerp(float3(.33,.84,.88),float3(.99,1.23,.57),leaf);
    }
    if(tile==12)
    {
        // Pick different windows of the photographed stone, retaining
        // the half-texel inset even for mirrored or rotated samples.
        float2 patch=frac(plant.tint*float2(7.89,13.17));
        float2 st=float2(uv.x*21-12,uv.y);
        if(stone && data.y>1.3) st=clamp(.5+pos.xz*1.32,.02,.98);
        if(plant.tint>.5) st=st.yx;
        float2 sampleUV=lerp(st,.03+.94*patch,.14+.53*frac(plant.shade*17));
        o.uv=float2((12+sampleUV.x)/21,sampleUV.y);
        if(data.x==31)
            o.color.rgb*=lerp(float3(.94,.77,.64),float3(.98,.58,.45),plant.tint)
                *(data.y<2.4 ? .78 : 1);
        else o.color.rgb*=.94;
    }
    if(data.x==32)
        o.color.rgb*=lerp(float3(1.44,1.49,.68),float3(1.81,1.12,.62),plant.tint);
    if(tile==11)
        o.color.rgb*=lerp(float3(.49,.91,1.04),float3(1.11,1.13,.75),plant.tint);
    if(tile==17 || tile==6 || tile==14 || tile==9 || tile==18)
        o.color.rgb*=lerp(float3(.29,.97,1.69),float3(1.29,1.27,.61),plant.tint);
    if(tile==19) o.color.rgb*=float3(1.74,1.26,.48);
    if(tile==20) o.color.rgb*=lerp(float3(.86,1,.65),float3(1.23,.61,.58),plant.tint);
    if(tile==15) o.color.rgb*=plant.tint<.35 ? float3(.19,.65,1.85) : float3(1.57,.22,.81);
    o.color.a=1-lighting/255; // Skip the ground normal beneath this plant.
    return o;
}
