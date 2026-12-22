// One immutable record per leaf or stalk on the source mesh. Match LeafRig
// in floraModels.h. All points below are relative to the plant root, in metres.
struct LeafRig
{
    float3 root; float flex;
    float3 tip; float wind;
    float3 pivot; float reach;
    float3 axis; float phase;
};
StructuredBuffer<LeafRig> rigs : register(t4);

float3 Around(float3 p,float3 pivot,float3 axis,float angle)
{
    float s,c;
    sincos(angle,s,c);
    float3 v=p-pivot;
    return pivot+v*c+cross(axis,v)*s+axis*dot(axis,v)*(1-c);
}

float3 RestPosition(float3 p,Plant plant,uint model)
{
    float2 r=plant.rotation;
    float2 xz=r*p.x+float2(-r.y,r.x)*p.z;
    if(model==4 || model==17)
    {
        float t=saturate((p.y-.4)/6);
        xz+=t*t*float2(1.29*(plant.tint-.5),1.56*(plant.shade-1));
    }
    return plant.scale*float3(xz.x,p.y+dot(xz,plant.grade),xz.y);
}

// Closest distance from a bone to the vertical player capsule. If the
// projected closest point lies outside the cylinder, use the end sphere.
float BoneDistance2(float3 a,float3 b,float height)
{
    float3 segment=b-a;
    float t=saturate(-dot(a.xz,segment.xz)/max(1.e-7,dot(segment.xz,segment.xz)));
    float3 p=a+t*segment;
    float y=clamp(p.y,.16,height);
    a.y-=y;
    float u=saturate(-dot(a,segment)/max(1.e-7,dot(segment,segment)));
    float3 delta=a+segment*u;
    return dot(delta,delta);
}

// Sample each bone in its rest pose. Never use the current vertex to
// choose a contact, a direction, a wind phase or a response magnitude.
float3 BendLeaf(float3 p,Plant plant,uint model,float2 binding,float phase,float fade)
{
    LeafRig bone=rigs[uint(binding.x)-1];
    float3 root=RestPosition(bone.root,plant,model);
    float3 tip=RestPosition(bone.tip,plant,model);
    float3 pivot=RestPosition(bone.pivot,plant,model);
    float3 limb=tip-root;
    float pressure=0;
    float2 away=0;
    float total=0;
    float reach=bone.reach*plant.scale;
    [branch] if(contact[0].w>0 && distance(plant.root+root,contact[0].xyz)<reach+5)
    {
        float radius=.57+min(.33,.15*reach);
        [loop] for(uint j=0;j<=uint(motion.x);++j)
        {
            float3 d=plant.root-contact[j].xyz;
            float dist2=min(BoneDistance2(d+root,d+pivot,contact[j].w),
                            BoneDistance2(d+pivot,d+tip,contact[j].w));
            float age=j==0 ? 0 : motion.y+.07*(j-1);
            float weight=(1-smoothstep(.19,radius,sqrt(dist2)))*(1-smoothstep(0,.71,age));
            float2 normal=d.xz+lerp(pivot.xz,tip.xz,.33);
            // Ramp in the unfinished interval. Inserting a trail sample
            // must not count the newest direction twice and jerk the leaf.
            float interval=j==0 && motion.x>0 ? saturate(motion.y/.07) : 1;
            float contribution=interval*weight*weight;
            away+=normal*rsqrt(max(.09,dot(normal,normal)))*contribution;
            total+=contribution;
            pressure=max(pressure,weight);
        }
    }
    float wave=windTime*(2.7+plant.tint)-phase+bone.phase*3;
    float flutter=bone.wind*fade*(sin(wave)+.36*sin(1.79*wave+bone.phase));
    float force=pressure*bone.flex;
    float3 direction=limb*rsqrt(max(1.e-6,dot(limb,limb)));
    // Apply the child first. The hinge endpoints are invariant under this
    // rotation, then both halves inherit exactly the same parent rotation.
    if(binding.y>0)
    {
        float3 a=RestPosition(bone.pivot-bone.axis,plant,model);
        float3 b=RestPosition(bone.pivot+bone.axis,plant,model);
        p=Around(p,(a+b)*.5,normalize(b-a),flutter*1.4-.57*force*abs(direction.y));
    }
    float2 lateral=away/max(.24,total);
    float2 outward=limb.xz*rsqrt(max(.01,dot(limb.xz,limb.xz)));
    // Upright shoots lean away. Low leaves sweep sideways across the
    // ground as the walker passes, instead of folding through the soil.
    float2 push=(.68*lateral+.32*outward)*force;
    float3 turn=cross(direction,float3(push.x,0,push.y))+float3(.47,0,-.88)*flutter;
    float angle=sqrt(max(1.e-12,dot(turn,turn)));
    return Around(p,root,turn/angle,angle);
}

float3 PosePlant(float3 pos,Plant plant,uint model,float2 binding)
{
    float3 p=RestPosition(pos,plant,model);
    float phase=dot(plant.root.xz+offset,float2(.084,.042));
    float fade=1-smoothstep(80,155,distance(plant.root.xz,cameraXZ));
    [branch] if(binding.x>0 && fade>0) p=BendLeaf(p,plant,model,binding,phase,fade);
    // A rigid parent rotation carries the crown, its fruit and branches
    // together. Walking only affects explicitly bound leaves and stalks.
    if(model<=1 || (model>=3 && model<=5) || (model>=14 && model<=17) || model==22)
    {
        float gust=sin(windTime*1.03-phase)+.41*sin(windTime*1.82-.61*phase+plant.tint);
        p=Around(p,0,normalize(float3(.47,0,-.88)),gust*.017*fade);
    }
    return plant.root+p;
}
