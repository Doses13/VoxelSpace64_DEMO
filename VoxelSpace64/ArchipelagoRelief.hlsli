// B11. Weathered limestone towers. Each selected district gets a high
// central massif and a broken ring of smaller, independently eroded stacks.
// Bound the ring inside its district so streamed samples need no neighbour list.
float KarstHeight(float2 p,float shore,float radius,float ground,float rough,
                  float regional,inout float2 section)
{
    float district=3040;
    int2 cell=int2(floor(p/district));
    float climate=Random(cell,6500);
    if(climate<.48 || shore<90 || radius<490) return ground;
    float2 center=(float2(cell)+.5)*district+
        (float2(Random(cell,6501),Random(cell,6502))-.5)*310;
    float2 delta=p-center;
    float extent=length(delta);
    if(extent>1380) return ground;
    float zone=smoothstep(90,370,shore)*smoothstep(490,1200,radius)*
        (1-smoothstep(980,1380,extent));
    float apron=28+.046*shore+17*regional+5*rough+1.5*Noise(p/27,6503);
    // Lower saddles into green valleys so each tower reads against the sky.
    float base=lerp(ground,apron,zone*.89);
    float2 warped=delta+float2(Noise(p/171,6504),Noise(p/162,6505))*26;
    float phase=Random(cell,6506)*6.2831853;
    float d=4,seed=0,scale=0,aspect=0,spire=0;
    [unroll] for(uint i=0;i<8;i++)
    {
        uint salt=6520+7*i;
        float roll=Random(cell,salt);
        if(i>3 && roll<.29) continue;
        float angle=phase+(i+Random(cell,salt+1)*.52)*.897598;
        float2 axis=float2(cos(angle),sin(angle));
        float orbit=i==0?0:lerp(465,904,Random(cell,salt+2));
        float2 v=warped-axis*orbit;
        float2 local=float2(dot(v,axis),dot(v,float2(-axis.y,axis.x)));
        float width=i==0 ? 302:lerp(106,233,roll);
        local.y*=lerp(1.04,1.48,Random(cell,salt+3));
        float distance=length(local)/width;
        if(distance<d)
        {
            d=distance;
            seed=Random(cell,salt+4);
            aspect=clamp(local.x/width,-1,1);
            spire=Random(cell,salt+5);
            scale=i==0 ? 1.14 : lerp(.36,.94,seed);
        }
    }
    if(d>1.68) return base;
    float flute=Noise(p/43,6600)+.38*Noise(p/16,6601)+.15*Noise(p/6,6602);
    float r=d+.098*rough+.039*flute;
    float lift=min(islandHeight*.46,lerp(680,1260,Random(cell,6507)))*scale*zone;
    // A buttressed foot, slender shaft, two asymmetric ledges and a much
    // wider overhanging cap. Floor and ceiling can both be well above sea.
    float lean=Noise(p/168,6603);
    float tilt=.12*aspect+.10*lean;
    float shaft=r+tilt+.036*flute;
    // Some stacks have lost the resistant cap, leaving narrower pinnacles.
    float remnant=smoothstep(.18,.70,seed);
    float toe=.76+.18*spire+.08*lean;
    float foot=.14*(1-smoothstep(toe-.19,1.48,shaft));
    float shelf=.15+.18*seed;
    float lower=foot+shelf*(1-smoothstep(toe-.21,toe+.12,shaft))+
        (.11+.09*seed)*(1-smoothstep(.46,.61,shaft));
    // Asymmetric erosion leaves a projecting lip on just one side.
    float ledge=lerp(.38,.67+.22*seed,remnant)+.18*tilt+.093*Noise(p/123,6604);
    float rim=r-.64*tilt;
    float vault=.878+.025*rough+.014*flute-.045*smoothstep(.22,max(.27,ledge),rim)+.068*aspect;
    float skirt=1-smoothstep(ledge-.16,ledge+.08,rim);
    float crown=.954+.009*rough+.002*flute+.025*(1-smoothstep(.15,.75,rim))+.058*aspect;
    float peakRadius=length(float2(r+.13*lean,.18*aspect));
    float pinnacle=(.05+.25*smoothstep(.38,.84,spire))*
        (1-smoothstep(.01,.26+.27*spire,peakRadius));
    float neck=.33+.20*(1-seed)+.055*flute;
    lower=lerp(lower,vault+.04,1-smoothstep(neck-.14,neck+.13,shaft));
    float upper=lerp(lower,crown+pinnacle,skirt);
    lower=lerp(upper,lower,remnant);
    float bed=base+lift*lower;
    if(lift>4 && r<1.42)
    {
        float air=lift*max(0,vault-lower)*(1-smoothstep(ledge+.08,ledge+.23,rim));
        section=float2(air,bed);
    }
    return base+lift*max(upper,lower);
}

// Work in the warped coordinate system used to place the island. Each
// half drains away from the divide. The same distance parameter controls
// the channel, its lakes and both lips, regardless of tile or LOD.
float RiverAxis(float s,float radius,int2 region,uint salt)
{
    return Noise(float2(s/430,1),salt+1)*.038*radius+
        Noise(float2(s/149,2),salt+2)*33+Noise(float2(s/54,3),salt+3)*6+
        (Random(region,salt)-.5)*radius*.21;
}

// Split the drop into a broken lip, a tall chute and a lower rapid.
// Fan each step out on dry land so the valley walls stay rounded.
float CascadeProfile(float s,float crossFlow,float apron,float rough)
{
    float reach=apron*56;
    float shift=4.1*sin(crossFlow*.27)+1.7*rough;
    float upper=smoothstep(8-reach,12+reach,s-shift*.56);
    float chute=smoothstep(-1.42-reach,1.42+reach,s+shift);
    float rapid=smoothstep(-13-reach,-8+reach,s-shift*.73);
    float fraction=.22+.12*sin(crossFlow*.38);
    return upper*fraction+chute*(.78-fraction)+rapid*.22;
}

// Elliptical blocks in stream coordinates. Their crests emerge through
// the sheet, leaving wet channels between them even at very low LOD.
float RiverBlock(float2 delta,float2 axes,float grain)
{
    float2 q=delta/axes;
    return sqrt(saturate(1-dot(q,q)+.17*grain));
}

void CutRiver(float2 p,float2 local,int2 region,uint salt,float radius,float peak,
              inout float ground,inout float water)
{
    if(radius<1850 || peak<100) return;
    bool overflow=(local.y<0)==(Random(region,salt+8090)<.5);
    salt+=local.y<0 ? 8111 : 8011;
    float along=abs(local.y);
    float t=along/radius;
    if(t<.014 || t>1.21) return;

    // A spring pond on small islands, a wider lake on some large ones.
    // Hold the stage flat to the outlet. Extend the bed back around the
    // head instead of fading a stream into the middle of a slope.
    float source=.128*radius;
    bool large=radius>=lakeMinIslandRadius && Random(region,salt+11)<lakeChance;
    float size=large ? lerp(lakeMinRadius,lakeMaxRadius,Random(region,salt+12)) :
        lerp(39,107,Random(region,salt+13));
    float sourceSize=min(.061*radius,size);
    float outlet=source+sourceSize*1.13;
    float x=local.x-RiverAxis(max(along,outlet),radius,region,salt);
    if(abs(x)>radius*.32+55) return;
    float noise=Noise(p/12,7710);
    float edge=1.4*noise+.45*Noise(p/4,7711);
    float sourceR=length(float2(x*.78,along-source))*(1+.12*Noise(p/48,7720))-sourceSize;

    float top=radius*lerp(.214,.277,Random(region,salt+4));
    float bottom=radius*lerp(.349,.418,Random(region,salt+5));
    float upper=top-along,lower=bottom-along;
    float drop=abs(upper)<abs(lower)?upper:lower;
    float pool=1-smoothstep(5,32,abs(drop+12));
    float width=(8+10*smoothstep(.15,.66,t)+pool*8+2*Noise(float2(along/91,0),salt+6))
        *lerp(.57,1,smoothstep(1850,4000,radius));
    float margin=max(abs(x)+edge-width,source-along);
    float shore=min(margin,sourceR);

    // Widen some reaches into through-lakes. Compress the grade on both
    // sides of the lake so there is no uphill step at either end.
    float station=max(outlet,along);
    float pond=sourceR;
    if(radius>=lakeMinIslandRadius && Random(region,salt+15)<lakeChance)
    {
        float mid=.5*(top+bottom);
        float lengthwise=min((bottom-top)*.21,radius*.037);
        float lakeR=length(float2(.56*x,along-mid))*(1+.13*Noise(p/62,7721))-lengthwise;
        pond=min(pond,lakeR);
        shore=min(shore,lakeR);
        float a=abs(along-mid);
        station=lerp(mid,station,smoothstep(lengthwise*1.19,lengthwise*2.1,a));
    }

    float grade=min(.092,peak/radius*.31);
    float flat=grade*max(0,.488*radius-station);
    // One lowland distributary per island spills into a lateral depression.
    // It shares the trunk's stage at the split, then stops in a level bowl.
    if(overflow && t>.37 && t<.56)
    {
        float side=Random(region,salt+16)<.5 ? -1 : 1;
        float across=side*x;
        float v=saturate(across/(.075*radius));
        // The overflow turns across the slope, so measure its banks
        // along the parent valley. Let meanders die out in the pond.
        float bend=.043*v+.009*sin(v*10.5)*4*v*(1-v);
        float armWidth=width*(.72+.18*Noise(p/34,7723));
        float arm=abs(along-(.424+bend)*radius)+edge-armWidth;
        arm=max(arm,max(.32*width-across,across-.077*radius));
        float basin=length(float2(.72*(across-radius*.075),along-.466*radius))*
                    (1+.14*Noise(p/29,7722))-.019*radius;
        float influence=smoothstep(.37,.418,t)*(1-smoothstep(.495,.56,t));
        float branch=min(arm,basin);
        float join=smoothstep(-4,4,shore-branch)*influence;
        float level=grade*max(0,.488*radius-min(along,.431*radius));
        flat=lerp(flat,level,join);
        pond=min(pond,basin);
        shore=lerp(shore,min(shore,branch),influence);
    }

    float bank=max(0,shore);
    if(bank>=radius*.185) return;
    float apron=smoothstep(0,68,bank);
    float offset=apron*Noise(p/48,7715)*38;
    float grain=Noise(p/2.8,7727)+.4*Noise(p/1.21,7728);
    float lip=3.8*Noise(float2(local.x/21,1),salt+7)+.8*Noise(float2(local.x/6,3),salt+8);
    float stage=flat+
        min(peak*.034,45)*CascadeProfile(upper+lip+offset,x,apron,grain)+
        min(peak*.022,28)*CascadeProfile(lower-.7*lip+offset,-x,apron,grain);

    float channel=saturate(-shore/width);
    float depth=(1.95+1.8*pool)*channel*(2-channel);
    depth=max(depth,min(lakeDepth,.19*sourceSize)*smoothstep(0,sourceSize*.7,-pond));
    float floodplain=bank*(.19+.13*Noise(p/63,7712))+.65*Noise(p/9,7713);
    float bed=stage-depth+smoothstep(0,5,bank)*floodplain+.27*bank+.13*Noise(p/6,7714);
    if(abs(drop)<36 && abs(x)<34)
    {
        float2 q=float2((abs(upper)<abs(lower)?x:-x)+.53*noise,drop);
        float block=6.7*RiverBlock(q-float2(-1,1),float2(2.75,7.6),grain);
        block=max(block,7*RiverBlock(q-float2(6,-6),float2(3.4,7.4),grain));
        block=max(block,6.8*RiverBlock(q-float2(-8,-9),float2(4.1,6),grain));
        block=max(block,5.6*RiverBlock(q-float2(-3,-16),float2(3.1,3.8),grain));
        block=max(block,6*RiverBlock(q-float2(9,-18),float2(4.2,5.6),grain));
        // Stagger the smaller outcrops below the last step.
        block=max(block,5*RiverBlock(q-float2(2,-22),float2(2.2,2.7),grain));
        bed+=min(block,5.8+.51*grain);
    }
    float valley=1-smoothstep(0,radius*.185,bank);
    float influence=smoothstep(.014,.062,t)*(1-smoothstep(1.155,1.21,t))*valley;
    // Never fill in open ocean just to meet the final reach.
    float mouth=smoothstep(.488,.55,t);
    ground=lerp(ground,lerp(bed,min(ground,bed),mouth),influence);
    water=max(water,seaLevel+stage*(1-smoothstep(3,17,bank))*smoothstep(.014,.062,t));
}

// Distances are terrain-local meters. Keep all relief in the same analytic
// function for streamed tiles, depth LODs and the 1 m walking cache.
float ArchipelagoHeight(float2 p,float inland,float radius,float peak,float core,
                        float type,float cove,float cliff,float normalizedDistance,out float2 section)
{
    section=0;
    float width=min(beachWidth,radius*.22);
    float rough=Fractal(p/87,2401);
    float coastNoise=Fractal(p/303,2402);
    float exposure=saturate(cliff+.43*coastNoise+.22*rough)*(1-cove);
    float flat=TidalFlat(p)*cove;
    float swell=Noise(p/48,2403);
    float edge=radius*.20;
    // Break up headlands while leaving the most sheltered sand arcs smooth.
    float offset=(rough*12+coastNoise*33)*(1-cove)*min(1,radius/650)
                +flat*swell*min(17,width*.2);
    float shore=inland+offset*(1-smoothstep(0,edge,abs(inland)));
    float apron=lerp(.18,.035,cove);
    float bank=lerp(1,.27,flat);
    float coast=shore*(shore>0 ? beachSlope*bank : apron);
    // Continue the ceiling field seaward across the lip. Interpolating
    // toward zero clearance there would seal the opening with a thin wall.
    [branch] if((padding&32) && cliff>.73 && shore>-32 && shore<54)
    {
        float cave=smoothstep(.51,.77,Noise(p/154,2464)+.14*rough);
        float depth=saturate(shore/43);
        float opening=cave*smoothstep(.73,.94,cliff)*sqrt(1-depth*depth)*(19+6*rough);
        if(opening>.04) section=float2(opening,-9);
    }
    if(shore<0)
    {
        // Patch reefs leave darker gaps and a navigable band inside the reef.
        float depth=-shore;
        float t=depth/max(1,edge);
        float shelf=smoothstep(0,1,t);
        float bed=lerp(max(-seaFloorDepth,coast),-seaFloorDepth,shelf);
        float reef=(1-smoothstep(.045,.18,abs(t-.44-.12*coastNoise)))
                  *smoothstep(-.36,.32,rough+.55*swell)*(1-exposure);
        bed=lerp(bed,max(bed,-2.2-3.8*abs(swell)),reef);
        float drop=-seaFloorDepth*smoothstep(0,min(30,edge),depth);
        return lerp(bed,drop,exposure);
    }

    float2 q=p/erosionScale;
    float2 fold=float2(Noise(q*.84,2410),Noise(q*.93,2411));
    q+=.39*fold;
    float massif=lerp(Fractal(q*.74,2412),ErodedNoise(q*.74,2412),.32);
    // Coarse folds guide successively smaller rock ribs instead of stacking
    // independent octaves at full amplitude on every slope.
    float ridge=1-abs(Noise(q*1.4,2413));
    float spur=1-abs(Noise(q*3.6,2414));
    float rib=1-abs(Noise(q*8.1,2415));
    float crest=smoothstep(.04,1.08,ridge)*(.63+.28*spur+.09*rib);
    float valley=Catchment(p);
    float rise=saturate(shore/max(1,radius*.8));
    float interior=pow(rise,shorePower);
    float shoulder=smoothstep(.28,1,core);
    float mountain=interior*(.77+.53*shoulder+hills*massif+ridgeStrength*(crest-.27)*.54);
    float volcanic=1-smoothstep(volcanoChance,volcanoChance+.035,type);
    float cone=pow(rise,.87)*(1+.14*massif+.11*crest);
    float rim=normalizedDistance+.032*coastNoise+.008*rough;
    cone-=craterDepth*.75*(1-smoothstep(.065,.192,rim));
    mountain=lerp(mountain,cone,volcanic*smoothstep(.13,.55,core));
    // Cap incision on tall summits. Small tributaries should not cut the
    // same fraction of a 3 km massif as they would a coastal hillside.
    float incision=min(.31*mountain,104/max(1,peak));
    mountain-=erosionStrength*incision*valley*(1-.55*volcanic);
    // Rare resistant plugs and eroded ledges above the foothills.
    float plug=smoothstep(.42,.86,Noise(q*2.6,2416)+.13*rough);
    mountain+=.52*fantasyStrength*smoothstep(.7,.98,type)*plug*smoothstep(.05,.34,rise);
    float stepHeight=.041+.038*type;
    float tier=mountain/stepHeight+.24*coastNoise;
    float ledge=(smoothstep(.34,.67,frac(tier))-frac(tier))*stepHeight;
    mountain+=.51*terraceStrength*ledge*smoothstep(.12,.47,core)*(1-valley);
    // Local buttresses replace the old uniform cliff ring. Limit relief in
    // meters on small islands so the shore does not dwarf the mountain.
    float ledgeWidth=lerp(76,10,exposure)+9*(1+swell);
    float wall=cliffStrength*smoothstep(.03,.96,exposure)*min(.17*peak,169)
              *smoothstep(0,ledgeWidth,shore)*(1-smoothstep(.08,.6,core));
    float scree=(rough*5.8+Noise(p/21,2430)*1.48+Noise(p/7.4,2431)*.38)
               *smoothstep(1,55,shore)*(1-.68*valley);
    float hillslope=peak*max(.085*rise,mountain)+wall+scree;
    float beach=coast+(.13*swell+.18*rough)*smoothstep(0,16,shore);
    float approach=cove*(1-smoothstep(width,3.8*width,shore));
    float result=lerp(hillslope,beach,approach);
    if(padding&64) result=KarstHeight(p,shore,radius,result,rough,coastNoise,section);
    result=clamp(result,0,islandHeight*(2.5+hills+fantasyStrength));
    if(!(padding&1)) result+=detailHeight*Fractal(p/detailWavelength,211)*smoothstep(0,.28,core);
    return max(result,0);
}
