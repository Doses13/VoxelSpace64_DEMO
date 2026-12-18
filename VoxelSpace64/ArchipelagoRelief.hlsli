// Distances are terrain-local meters. Keep all relief in the same analytic
// function for streamed tiles, depth LODs and the 1 m walking cache.
float ArchipelagoHeight(float2 p,float inland,float radius,float peak,float core,
                        float type,float cove,float cliff,float normalizedDistance,out float clearance)
{
    clearance=0;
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
    float cap=0;
    [branch] if((padding&32) && cliff>.35 && shore>-64 && shore<190 && cliffStrength>0)
    {
        float headland=smoothstep(.35,.9,cliff)*smoothstep(300,1350,radius)*saturate(cliffStrength*1.55);
        float grooves=Noise(p/29,2461)+.42*Noise(p/11,2462);
        float fluting=Noise(p/126,2463)+.32*grooves;
        float reach=headland*(75+38*coastNoise+36*fluting+16*rough);
        float arch=saturate(shore/max(1,reach));
        float vault=sqrt(saturate(1-arch*arch));
        float support=smoothstep(-.60,-.12,Noise(p/84,2464)+.31*rough);
        float opening=headland*support*vault*(74+29*fluting+21*rough+6*grooves);
        clearance=max(0,opening);
        float shoulder=4+26*saturate(.55+fluting+.45*rough);
        cap=headland*min(peak*.19,174)*(.73+.33*fluting+.21*coastNoise+.15*rough);
        cap*=smoothstep(0,shoulder,shore)*(1-smoothstep(42,190,shore));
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
    float massif=ErodedNoise(q*.74,2412);
    // Coarse folds guide successively smaller rock ribs instead of stacking
    // independent octaves at full amplitude on every slope.
    float ridge=1-abs(Noise(q*1.4,2413));
    float spur=1-abs(Noise(q*3.6,2414));
    float rib=1-abs(Noise(q*8.1,2415));
    float crest=ridge*ridge*(.51+.31*spur+.18*rib);
    float valley=Catchment(p);
    float rise=saturate(shore/max(1,radius*.8));
    float interior=pow(rise,shorePower);
    float shoulder=smoothstep(.28,1,core);
    float mountain=interior*(.77+.53*shoulder+hills*massif+ridgeStrength*(crest-.19)*.82);
    float volcanic=1-smoothstep(volcanoChance,volcanoChance+.035,type);
    float cone=pow(rise,.87)*(1+.14*massif+.11*crest);
    float rim=normalizedDistance+.032*coastNoise+.008*rough;
    cone-=craterDepth*.75*(1-smoothstep(.065,.192,rim));
    mountain=lerp(mountain,cone,volcanic*smoothstep(.13,.55,core));
    // Cap incision on tall summits. Small tributaries should not cut the
    // same fraction of a 3 km massif as they would a coastal hillside.
    float incision=min(.46*mountain,190/max(1,peak));
    mountain-=erosionStrength*incision*valley*(1-.55*volcanic);
    // Rare resistant plugs and eroded ledges above the foothills.
    float plug=smoothstep(.42,.86,Noise(q*2.6,2416)+.13*rough);
    mountain+=fantasyStrength*smoothstep(.7,.98,type)*plug*smoothstep(.05,.34,rise);
    float stepHeight=.041+.038*type;
    float tier=mountain/stepHeight+.24*coastNoise;
    float ledge=(smoothstep(.34,.67,frac(tier))-frac(tier))*stepHeight;
    mountain+=terraceStrength*ledge*smoothstep(.12,.47,core)*(1-valley);
    // Local buttresses replace the old uniform cliff ring. Limit relief in
    // meters on small islands so the shore does not dwarf the mountain.
    float ledgeWidth=lerp(54,5,exposure);
    float wall=cliffStrength*exposure*min(.17*peak,169)
              *smoothstep(0,ledgeWidth,shore)*(1-smoothstep(.08,.6,core));
    float scree=(rough*5.8+Noise(p/21,2430)*1.48+Noise(p/7.4,2431)*.38)
               *smoothstep(1,55,shore)*(1-.68*valley);
    float hillslope=peak*max(.085*rise,mountain)+wall+cap+scree;
    float beach=coast+(.13*swell+.18*rough)*smoothstep(0,16,shore);
    float approach=cove*(1-smoothstep(width,3.8*width,shore));
    float result=lerp(hillslope,beach,approach);
    result=clamp(result,0,islandHeight*(2.5+hills+fantasyStrength));
    if(!(padding&1)) result+=detailHeight*Fractal(p/detailWavelength,211)*smoothstep(0,.28,core);
    return max(result,0);
}
