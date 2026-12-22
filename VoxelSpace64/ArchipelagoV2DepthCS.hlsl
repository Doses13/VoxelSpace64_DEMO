#define VS64_ARCHIPELAGO_V2
#include "TerrainGenerationConstants.hlsli"

RWByteAddressBuffer heights : register(u0);
RWByteAddressBuffer waterHeights : register(u1);
RWByteAddressBuffer clearances : register(u2);

// Tilted joint sets. Each block has its own joint offset, top plane and
// chamfered corners. An overlapping, offset second bed breaks the grid.
float Block(float2 p,float2 width,float bevel,uint salt)
{
    float2 uv=p/width;
    int2 cell=int2(floor(uv));
    float2 f=frac(uv)-.5;
    float2 extent=.35+.13*float2(Random(cell,salt),Random(cell,salt+1));
    float2 d=abs(f)-extent;
    float edge=max(max(d.x,d.y),.7071*(d.x+d.y)+.052);
    float top=.32+.65*Random(cell,salt+2)+dot(f,float2(.12,-.06));
    return top*(1-smoothstep(-bevel,.012,edge));
}

float Jointed(float2 q,float size)
{
    float2 p=mul(float2x2(.932,.362,-.362,.932),q)/size;
    p+=.064*float2(Noise(p/1.6,9443),Noise(p/1.9,9444));
    return max(Block(p,float2(1,.74),.09,9445),
           .74*Block(p+.43,float2(.65,.52),.115,9449));
}

// The mainland has a sheltered interior and several tapered, crooked
// headlands. Work in the island frame so the same cap applies at any yaw.
float Coast(Island a,float2 p)
{
    float R=a.radius;
    float2 u=a.q/R;
    float2 v=u+float2(Random(a.key,9610),Random(a.key,9611))*19;
    float radial=length(u);
    float rim=.735-radial+.125*Noise(v*2.8,9125);
    uint arms=1+uint(3*Random(a.key,9606));
    [unroll] for(uint k=0;k<3;k++)
    {
        if(k>=arms) continue;
        uint salt=9620+k*5;
        float s,c;
        sincos(2.0944*k+1.45*Random(a.key,salt),s,c);
        float2 arm=mul(float2x2(c,s,-s,c),u);
        float run=lerp(.78,1.058,Random(a.key,salt+1));
        float t=saturate((arm.x-.42)/(run-.42));
        float bend=(Random(a.key,salt+2)-.5)*t*t*.42;
        float width=lerp(.263,.075+.075*Random(a.key,salt+3),t);
        float d=length(float2(arm.x-lerp(.42,run,t),arm.y-bend));
        rim=max(rim,width-d);
    }
    float bays=.108*Noise(v*5.7,9120)+.05*Noise(v*12,9121)+.021*Noise(v*25,9122);
    rim=max(.607-radial,rim+1.54*coastDistortion*bays);
    float lace=min(R*.026,68.)*(.71*Noise(p/207,9123)+.29*Noise(p/78,9124))
              +min(6.,.008*R)*Noise(p/31,9126);
    return min(rim*R+lace,(1.235-radial)*R);
}
// A contoured table has a steep scarp on the seaward side and long grassy
// approaches elsewhere. Jointed ribs stand out from the face, leaving gaps.
float Scarp(float2 q,float signedDist,float height,float ramp,float broken)
{
    float slope=lerp(max(5.,.095*height),height*4.9+28,ramp);
    float edge=signedDist+2.7*Noise(q/21,9165)+.65*Noise(q/6,9166);
    float main=smoothstep(-slope*.5,slope*.5,edge);
    float apron=(1-smoothstep(.0,1.,abs(edge+14)/54))*(1-ramp)*broken;
    if(apron>0)
    {
        float ribs=Jointed(q,24);
        float toe=Jointed(q+29,9.5);
        main=max(main,apron*(.89*ribs+.22*toe));
    }
    return height*main;
}

// Signed distance to an irregular waterline. The shallow dry rim is a
// continuous walking bench even where the adjoining hills are steep.
float Basin(float2 p,float2 v,float radius,uint salt)
{
    float2 uv=v/radius;
    float2 bend=.21*float2(Noise(uv*1.6,salt),Noise(uv*1.8,salt+1));
    float d=length(uv+bend)-1+.091*Noise(uv*3,salt+2);
    // A sheltered lobe and a promontory on opposite shores. Salt and
    // location choose their orientation so the ponds don't all point east.
    float s,c;
    sincos(6.2831853*Random(int2(0,0),salt+4)+Noise(p/1400,salt+5),s,c);
    float2 side=mul(float2x2(c,s,-s,c),uv+.38*bend);
    d=min(d,length(side-float2(.94,.19))-.49);
    d=max(d,.40-length(side+float2(1.07,.24)));
    return d*radius+2.1*Noise(p/12,salt+3);
}

void Bank(float2 p,float edge,float stage,float depth,float bench,float fall,
          inout float ground,out float water)
{
    float rim=.37+.033*max(0,edge)+.092*Noise(p/16,9198);
    float channel=lerp(-depth,rim,smoothstep(-min(11.,depth*2.5),2.,edge));
    float join=smoothstep(bench,bench+max(25.,bench*1.2),edge);
    // Where a pond cuts into a high table, expose fractured buttresses
    // outside the walking bench instead of smoothing the cliff into a bowl.
    if(join>0 && join<1 && ground>stage+12)
    {
        float ribs=max(Jointed(p,27),.54*Jointed(p+36,11));
        float ledge=smoothstep(0,.23,join)*saturate(.96*ribs);
        join=lerp(join,max(join,ledge),smoothstep(12,50,ground-stage));
    }
    ground=lerp(stage+channel,ground,join);
    // Extend the stage into dry banks for shore habitats, but never flood
    // lower land beyond the bank. The wet edge remains bed < stage.
    water=join>0 ? max(0,min(stage,ground-.1)) : stage;
    water*=1-smoothstep(bench*1.6,bench*2.2,edge);
    if(fall>0 && edge<0)
    {
        float ledges=Jointed(p,6.8);
        ground+=fall*smoothstep(.43,.88,ledges)*(depth+2.6);
    }
}

// Measure every arm in the parent channel's meandering reference frame.
// The first point is on the trunk and the last is inside a lake. Reversing
// the downstream component makes a feeder instead of an overflow arm.
float LakeArm(float2 p,float2 river,float station,float2 delta,float width,float radius,uint salt)
{
    float2 v=river-float2(0,station);
    float t=dot(v,delta)/dot(delta,delta);
    float along=saturate(t);
    float len=length(delta);
    float across=dot(v,float2(-delta.y,delta.x))/len;
    float sway=(.106*Noise(float2(3*along,1),salt)+.027*Noise(float2(9*along,3),salt+1));
    float margin=abs(across-4*along*(1-along)*len*sway)-width+1.4*Noise(p/32,salt+2);
    margin=max(margin,len*max(-t,t-1)-width);
    if(distance(v,delta)<radius*2+125)
        margin=min(margin,Basin(p,v-delta,radius,salt+3));
    return margin;
}

// One stage per cross section, including the junctions and their lakes.
// Keep channels deep through the surf even where they cross a rock belt.
void Outlet(float2 p,float edge,float stage,float coast,float spray,float fall,
            inout float ground,out float water)
{
    float depth=lerp(4.6,min(lakeDepth,9.),1-smoothstep(-84,-24,edge));
    float original=ground;
    float bench=47+23*Noise(p/260,9596)+7*Noise(p/91,9597);
    Bank(p,edge,stage,depth,lerp(bench,7,spray),fall,ground,water);
    ground=lerp(original,ground,smoothstep(-60,-32,coast));
}

// Separate catchments drain across the flanks. Their spring lakes sit
// below the cap. The broad, uninterrupted lower reaches offer a way inland
// even on islands where the central valley ends at a waterfall.
void FlankRiver(Island a,float2 p,float plain,float coast,inout float ground,inout float water)
{
    float R=a.radius;
    float y=abs(a.q.x);
    bool east=a.q.x>0;
    if(y<.178*R || abs(a.q.y)>.5*R) return;
    if(R<6800 && east!=(Random(a.key,9470)<.5)) return;
    uint salt=east ? 9480 : 9530;
    float side=east ? 1 : -1;
    float source=R*lerp(.266,.295,Random(a.key,salt));
    float join=R*lerp(.393,.442,Random(a.key,salt+1));
    float fork=R*lerp(.462,.50,Random(a.key,salt+2));
    float base=R*lerp(.043,.105,Random(a.key,salt+3));
    float size=saturate(R/8600);
    float w=lerp(17,29,size);
    float pond=lerp(lakeMinRadius,min(.043*R,lakeMaxRadius),pow(Random(a.key,salt+4),1.9));
    float run=max(source+pond*1.6,y);
    float axis=base+.041*R*Noise(float2(run/(.164*R),4),salt+5)
                   +38*Noise(float2(run/287,8),salt+6)+7*Noise(float2(run/85,3),salt+7);
    float x=a.q.y-axis;
    float2 reach=float2(x,y);
    float width=w*(.81+.34*smoothstep(join-180,join+180,y)) + 4*Noise(p/142,salt+8);
    float edge=max(source-y,abs(x)-width+1.6*Noise(p/25,salt+9));
    if(abs(y-source)<pond*2+130)
        edge=min(edge,Basin(p,float2(x*.9,y-source),pond,salt+10));
    // Offset headwaters flow together. A lower fork fills a sheltered lake
    // on the opposite bank. Both connections share the trunk's flat stage.
    float spread=lerp(.099,.145,Random(a.key,salt+18));
    edge=min(edge,LakeArm(p,reach,join,R*float2(side*spread,-.091),.68*w,
                          min(lakeMaxRadius,R*lerp(.012,.049,Random(a.key,salt+19))),salt+20));
    edge=min(edge,LakeArm(p,reach,fork,R*float2(-side*.094,.059),.63*w,
                          min(lakeMaxRadius,R*lerp(.019,.079,Random(a.key,salt+29))),salt+30));
    edge=max(edge,175+.178*R-y);
    if(edge>180) return;
    float stage=(plain-1.45)*(1-.98*smoothstep(.557,.68,y/R));
    stage=min(stage,max(0,coast*.026));
    Outlet(p,edge,stage,coast,0,0,ground,water);
}

// A lake, a perched bowl, two distinct lips and a winding outlet are all
// measured in the same downstream coordinate. Stage never follows bank noise.
void Watershed(Island a,float2 p,float lip,float high,float low,float plain,
               float coast,inout float ground,inout float water)
{
    float R=a.radius;
    float2 q=a.q;
    float y=q.y;
    float source=R*.137;
    float pond=lerp(lakeMinRadius,min(.054*R,lakeMaxRadius),Random(a.key,9211));
    if(y<source-pond*1.9-120 || abs(q.x)>.24*R+310) return;
    float size=saturate(R/8100);
    float gap=lerp(74,147,size);
    float upper=lip-gap;
    // Short quiet stretches at both lips keep the falling ribbons aligned.
    float course=max(y,source+pond*1.4);
    float bend=smoothstep(72,338,min(abs(course-lip),abs(course-upper)));
    float axis=R*.050*Noise(float2(course/(R*.204),7),9212)
              +bend*(42*Noise(float2(course/284,1),9213)+8*Noise(float2(course/94,1),9214));
    float x=q.x-axis;
    float width=lerp(10,18,size)+3*Noise(p/73,9215)+14*smoothstep(lip+95,lip+410,y);
    float spray=1-smoothstep(12,50,min(abs(y-lip),abs(y-upper)));
    float channel=abs(x)-width*(1+.44*spray)+1.7*Noise(p/10,9216)+.57*Noise(p/3,9217);
    float edge=max(channel,source-y);
    if(abs(y-source)<pond*1.8+80)
        edge=min(edge,Basin(p,float2(.84*x,y-source),pond,9220));
    if(R>4650)
    {
        float signX=Random(a.key,9401)<.5 ? 1 : -1;
        float2 reach=float2(x,y);
        float w=lerp(11,16,size);
        edge=min(edge,LakeArm(p,reach,.265*R,R*float2(.112*signX,-.092),
                              w,min(.036*R,lakeMaxRadius),9410));
        edge=min(edge,LakeArm(p,reach,.50*R,R*float2(-.097*signX,.071),
                              w,min(R*lerp(.018,.052,Random(a.key,9429)),lakeMaxRadius),9420));
    }
    float pool=lerp(39,83,size);
    if(abs(y-lip)<pool*4)
    {
        // A shallow horseshoe pool with a downstream beach and rock shoulders.
        float bowl=Basin(p,float2(x*.86,(y-lip-pool*.89)*1.13),pool,9226);
        edge=min(edge,max(bowl,lip+9-y));
        float shelf=Basin(p,float2(x*1.14,(y-upper-gap*.39)*1.51),gap*.44,9231);
        edge=min(edge,max(shelf,max(upper+3-y,y-lip+7)));
    }
    if(edge>210) return;
    float crest=2.0*Noise(float2(q.x/12,7),9235)+.63*Noise(float2(q.x/3,8),9236);
    // Continue fractured dry ribs right up to the spillway. The central
    // stream keeps its own profile and cannot be dammed by a buttress.
    float flank=smoothstep(3,21,edge);
    crest+=flank*(9*Noise(float2(q.x/18,1),9237)+3*Noise(float2(q.x/6,1),9238));
    float lowerFall=1-smoothstep(-4,5,y-lip+crest);
    float upperFall=1-smoothstep(-3,3,y-upper+crest*.63);
    // Only the tidal reach follows the shore. Applying this limit to
    // the upland stage flattens both waterfalls on compact islands.
    float lower=(plain-1.35)*(1-.98*smoothstep(.589,.71,y/R));
    float stage=min(lower,max(0,coast*.022))+low*lowerFall+high*upperFall;
    float fall=max(4*lowerFall*(1-lowerFall),4*upperFall*(1-upperFall));
    Outlet(p,edge,stage,coast,spray,fall,ground,water);
}

// A large basin on the quiet side of the divide. It may have a chain of
// small satellite pools. No regular grid of equally sized ponds.
void LakeDistrict(Island a,float2 p,float plain,float coast,inout float ground,inout float water)
{
    float R=a.radius;
    float side=Random(a.key,9600)<.5 ? 1 : -1;
    float2 center=float2(side*lerp(.17,.31,Random(a.key,9673)),-.376)*R;
    float2 v=a.q-center;
    if(abs(v.x)>.4*R || abs(v.y)>.278*R || a.q.y>-.142*R) return;
    float radius=lerp(min(lakeMinRadius,R*.047),min(lakeMaxRadius,R*.12),
                      pow(Random(a.key,9636),1.55));
    float edge=Basin(p,v*float2(.83,1.09),radius,9640);
    [unroll] for(uint i=0;i<6;i++)
    {
        uint salt=9700+i*10;
        if(Random(a.key,salt)>lakeChance*.78) continue;
        float2 off=float2(.58,.322)*(float2(Random(a.key,salt+1),Random(a.key,salt+2))-.5);
        float r=lerp(lakeMinRadius,min(lakeMaxRadius,.037*R),pow(Random(a.key,salt+3),2.6));
        if(length(v-R*off)<r*2+124)
            edge=min(edge,Basin(p,v-R*off,r,salt+4));
    }
    if(edge>110) return;
    // Close the shore well before the outer support, even on small islands.
    edge=max(edge,120+max(abs(v.x)-.4*R,abs(v.y)-.278*R));
    edge=max(edge,120+a.q.y+.142*R);
    edge=max(edge,165-coast);
    Bank(p,edge,plain-1.1,min(lakeDepth,9.),45,0,ground,water);
}
// Erosion cuts radial gullies below the rim. A saddle remains between
// adjoining cones because the surfaces meet at their higher profile.
float Cone(float2 v,float radius,float height,uint salt)
{
    float2 uv=v/radius;
    float d=length(uv);
    if(d>=1) return 0;
    float2 radial=uv/max(d,.08);
    float flutes=abs(Noise(radial*3.5+uv*1.4,salt)+.3*Noise(uv*17,salt+1));
    float skirt=(1-d)*(1-d*.35);
    float rim=smoothstep(.07,.16,d+.022*Noise(uv*13,salt+2));
    float bowl=craterDepth*(1-rim);
    return height*skirt*(1-bowl-ridgeStrength*.45*flutes*smoothstep(.08,.4,d));
}

float Landscape(float2 p,out float water)
{
    water=0;
    Island a=IslandAt(p);
    float2 q=a.q;
    float R=a.radius;
    if(landCoverage<=0 || length(q)>1.27*R) return -seaFloorDepth;
    float coast=Coast(a,p);
    float ocean=-seaFloorDepth;
    float shelf=clamp(.099*R,65.,650.);
    if(coast< -shelf) return ocean;
    float size=saturate(R/8200);
    float plain=lerp(5.,16.,size)*(.85+.3*Random(a.key,9171));
    float dry=max(0,coast);
    // The surf rolls over a smooth strip. Beyond the strand, even very
    // large islands have low relief prairies between the isolated ranges.
    float shore=min(coast*beachSlope,plain);
    shore=lerp(shore,plain,smoothstep(beachWidth,beachWidth+plain*9,dry));
    if(coast<0)
        shore=lerp(max(ocean,.16*coast),ocean,smoothstep(36,shelf,-coast));
    float grass=1.27*Noise(p/322,9172)+.42*Noise(p/105,9173)+.14*Noise(p/32,9174);
    float ground=shore+smoothstep(17,170,coast)*grass;
    if(coast<135 && coast> -63)
    {
        float belt=OutcropBelt(p)*smoothstep(-63,-16,coast)*(1-smoothstep(48,135,coast));
        if(belt>0)
        {
            float slabs=Jointed(q,24);
            float chips=Jointed(q-8,7);
            float ledge=belt*(1.4+11.8*slabs+2.7*chips);
            ground+=ledge;
        }
    }
    if(coast<=-60) return ground;

    float summit=min(islandHeight*pow(R/maxRadius,heightSizePower),R*.275);
    float lip=R*lerp(.337,.439,Random(a.key,9177));
    float low=min(R*.014,cliffStrength*lerp(79.,184.,Random(a.key,9178)));
    float high=low*lerp(.23,.53,Random(a.key,9179));
    bool river=R>max(3000.,lakeMinIslandRadius) && a.moisture>.37 && Random(a.key,9007)<lakeChance;
    bool columns=Random(a.key,9008)<terraceStrength;
    if(coast>0)
    {
        float2 u=q/R;
        // The cap feeds the river. Flank routes spread the same climb over
        // several hundred metres instead of enclosing the peak in a wall.
        float ramp=smoothstep(.13,.39,abs(u.x)+.125*Noise(q/(.23*R),9164));
        float front=lip-q.y+R*(.085*Noise(q/(.22*R),9127)-.16*abs(u.x))*smoothstep(.025,.18,abs(u.x));
        // Break the outline into broad buttresses and narrow re-entrants.
        // Keep a solid table under the two headwater lakes and the lips.
        float2 table=float2(1.68*u.x,1.05*(u.y-.125));
        float erosion=.092*Noise(p/(.138*R),9128)+.037*Noise(p/(.054*R),9129)
                     +.014*Noise(p/(.021*R),9130);
        float apron=.41-length(table)+erosion*smoothstep(.27,.46,length(table));
        float cap=min(front,apron*R);
        if(river && abs(q.y-lip)<700)
        {
            // The old escarpment survives as two unequal promontories
            // framing the plunge pool. Their inland ends merge into the cap.
            float valley=R*.050*Noise(float2(lip/(R*.204),7),9212);
            float across=q.x-valley;
            float span=lerp(.65,1.,size);
            float2 spur=float2((abs(across)/span-229)*1.45,q.y-lip+69);
            float bluff=(across<0 ? 224. : 276.)-length(spur)+29*Noise(q/94,9251);
            cap=max(cap,min(bluff*span,abs(across)-124*span+13*Noise(q/47,9252)));
        }
        float plateau=0;
        if(river || columns)
        {
            plateau=Scarp(q,cap,low,ramp,1);
            plateau+=Scarp(q+153,cap-lerp(74,147,size),high,ramp,.83);
        }
        // Put the upland mass off the drainage axis. A gentler saddle
        // remains on its inland side, with deeply fluted ridges elsewhere.
        float2 v=FromSummit(a);
        float d=length(v*float2(2.87,3.8));
        float valley=.165*Noise(q/(R*.115),9285)+.071*Noise(q/(R*.056),9286);
        d+=valley*smoothstep(.46,.92,d);
        float toe=1-smoothstep(0,1,d);
        float pass=1-smoothstep(.017,.074,abs(Shoulder(v)+.013*Noise(p/554,9183)));
        pass*=1-smoothstep(0,.09,v.x);
        float mountains=summit*toe;
        if(toe>0)
        {
            float ridge=abs(Noise(q/(R*.107),9185)+.36*Noise(q/(R*.036),9186));
            float crags=1-abs(Noise(q/(R*.023),9187));
            float relief=ridgeStrength*(.59*(.52-ridge)+.21*(crags-.5));
            mountains*=1+(1-pass)*relief*smoothstep(.025,.21,d);
        }
        float side=Random(a.key,9600)<.5 ? 1 : -1;
        if(Random(a.key,9194)<volcanoChance)
        {
            float2 vent=float2(-side*lerp(.39,.58,Random(a.key,9195)),.28+.08*Random(a.key,9196));
            mountains=max(mountains,Cone(u-vent,.196,summit*.73,9260));
            if(R>5500 && Random(a.key,9184)>.34)
            {
                float2 north=float2(.18*(Random(a.key,9609)-.5),-.549);
                mountains=max(mountains,Cone(u-north,.188,summit*.69,9270));
            }
        }
        // One belt of rolling foothills, separated from broad plains.
        float2 belt=u-float2(.47*side,-.012);
        float hillZone=length(belt*float2(1.15,1.53))+.07*Noise(p/985,9280);
        float bulge=.50+.35*Noise(p/428,9282)+.135*Noise(p/235,9283)+.025*Noise(p/83,9284);
        float hillsHeight=hills*size*226*bulge*(1-smoothstep(.18,.47,hillZone));
        hillsHeight*=smoothstep(135,625,coast);
        // Nested tablelands, with broad, quiet tops and broken cliff rims.
        // Each contour has its own setback. Open occasional sloping passes.
        float mesas=0;
        if(columns && R>1700)
        {
            float2 region=u-float2(.345*side,.356);
            float rim=R*(.306-length(region*float2(.84,1.17))
                        +.047*Noise(q/(.102*R),9189)+.016*Noise(q/(.04*R),9190));
            float rise=cliffStrength*lerp(30,112,size);
            if(rim> -360)
            {
                float access=smoothstep(.33,.75,Noise(p/612,9193));
                float step=R*.086;
                mesas=Scarp(q,rim,rise,access,1)
                     +Scarp(q+59,rim-step+28*Noise(p/370,9191),rise*.74,access,1)
                     +Scarp(q-37,rim-step*2.21,rise*1.19,access,1);
                hillsHeight*=1-smoothstep(-330,0,rim);
            }
        }
        ground+=hillsHeight+(mountains+mesas+plateau)*smoothstep(50,clamp(.13*R,60.,455.),coast);
    }
    if(river)
    {
        Watershed(a,p,lip,high,low,plain,coast,ground,water);
        if(R>4500) FlankRiver(a,p,plain,coast,ground,water);
    }
    if(R>max(5000.,lakeMinIslandRadius) && a.moisture>.28 && Random(a.key,9661)<lakeChance && coast>0)
        LakeDistrict(a,p,plain,coast,ground,water);
    return ground;
}

[numthreads(8,8,1)]
void CSMain(uint3 id : SV_DispatchThreadID)
{
    if(any(id.xy>=outputSize)) return;
    float water;
    float bed=Landscape(WorldPosition(id.xy),water);
    uint address=((padding&2)?detailOffset:0)+id.y*rowPitch+id.x*4;
    heights.Store(address,asuint(seaLevel+bed));
    waterHeights.Store(address,asuint(seaLevel+water));
    if(padding&16) clearances.Store(address,0);
}
