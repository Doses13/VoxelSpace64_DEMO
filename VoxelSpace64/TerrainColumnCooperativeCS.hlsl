// Measured production defaults. Diagnostic variants override these explicitly.
#ifndef VS64_COLUMN_LOD_BITS
#define VS64_COLUMN_LOD_BITS 1
#endif
#ifndef VS64_COLUMN_STEP_MULTIPLIER
#define VS64_COLUMN_STEP_MULTIPLIER 1.0
#endif
#ifndef VS64_COLUMN_COOPERATIVE_FILL
#define VS64_COLUMN_COOPERATIVE_FILL 1
#endif
#include "TerrainColumnConstants.hlsli"
#include "Planet.hlsli"
#include "TerrainColumnSampling.hlsli"

RWStructuredBuffer<ColumnPixel> columnPixels : register(u0);
RWStructuredBuffer<uint4> columnStates : register(u1);

// One group owns one complete column. Wave lane mapping is recorded rather
// than assuming that a group thread index is its hardware lane index.
groupshared uint waveLane[32];
groupshared uint scanA[32], scanB[32], queryFlags[32];
groupshared float heights[32];
groupshared uint sharedSkip, sharedQueries;
#if VS64_COLUMN_COOPERATIVE_FILL
groupshared ColumnPixel spanPixels[32];
groupshared uint spanPrefix[32];
#endif

// A floor has one horizon. A shelf can cover any subset of rows above
// that horizon, including several disconnected silhouettes along one ray.
// One group owns the column. Only initialize this mask at the first shelf.
groupshared uint occupied[1024];
groupshared uint2 slabs[32];
groupshared float shelfR[32];
groupshared uint shelfColor[32];
groupshared uint firstShelf;

bool RoofHit(uint row)
{
    return (occupied[(row>>5)&1023] & (1u<<(row&31)))!=0;
}

uint ProjectRow(float height,float radius)
{
    float elevation=ColumnAngle(height-columnCamera.y,radius);
    return uint(clamp(ceil((columnAngles.w-elevation)/(columnAngles.w-columnAngles.z)*columnSize.y-.5),0.0,float(columnSize.y)));
}

// Process the nearest sample which extends the known opaque run. Every
// lane helps paint it. The bitmap preserves older hits outside this run.
void PaintShelves(uint lane,bool singleWave,uint x,uint2 span,float r,
                  float2 coordinate,uint lod,inout uint2 run,inout uint firstRow)
{
    bool visible=span.x<span.y && (span.x<run.x || span.y>run.y);
    if(singleWave)
    {
        if(!WaveActiveAnyTrue(visible)) return;
    }
    slabs[lane]=span;
    shelfR[lane]=r;
    if(span.x<span.y) shelfColor[lane]=ColumnColor(coordinate,lod,0);
    GroupMemoryBarrierWithGroupSync();
    uint start=0;
    [loop] while(start<32)
    {
        bool draw=lane>=start && span.x<span.y && (span.x<run.x || span.y>run.y);
        uint source;
        if(singleWave) source=WaveActiveMin(draw?lane:32);
        else
        {
            if(lane==0) firstShelf=32;
            GroupMemoryBarrierWithGroupSync();
            if(draw) InterlockedMin(firstShelf,lane);
            GroupMemoryBarrierWithGroupSync();
            source=firstShelf;
            GroupMemoryBarrierWithGroupSync();
        }
        if(source==32) break;
        if(firstRow==columnSize.y)
        {
            for(uint word=lane;word*32<columnSize.y;word+=32) occupied[word]=0;
            GroupMemoryBarrierWithGroupSync();
        }
        uint2 s=slabs[source];
        uint hi=s.y;
        uint lo=s.x;
        bool joined=lo<=run.y && hi>=run.x;
        uint upper=joined ? clamp(run.x,lo,hi)-lo : hi-lo;
        uint lower=joined ? hi-clamp(run.y,lo,hi) : 0;
        // Clip away the already opaque middle of an overlapping slab.
        ColumnPixel rock;
        rock.gradient=0; rock.intercept=columnCamera.y;
        rock.radius=shelfR[source];
        rock.color=shelfColor[source];
        for(uint k=lane;k<upper+lower;k+=32)
        {
            uint row=k<upper ? lo+k : hi-lower+(k-upper);
            uint old,bit=1u<<(row&31);
            InterlockedOr(occupied[row>>5],bit,old);
            if(!(old&bit))
            {
                ColumnPixel hit=rock;
                // Expanding downward exposes the underside. Keep it distinct
                // from the sunlit upper surface even on a grazing ray.
                uint code=(k>=upper || (!joined && lo==0)) ? 252u : 253u;
                hit.color=(rock.color&0xffffff)|(code<<24);
                columnPixels[ColumnPixelIndex(x,row)]=hit;
            }
        }
        firstRow=min(firstRow,lo);
        if(joined) run=uint2(min(lo,run.x),max(hi,run.y));
        else run=s;
        start=source+1;
    }
    GroupMemoryBarrierWithGroupSync();
}

bool ColumnInterval(float2 direction, inout float start, inout float end)
{
    if (columnTiled || columnGenerated) return true;
    float2 hi=float2(columnMapSize-1)*columnScale;
    [unroll] for (uint axis=0;axis<2;++axis)
    {
        float origin=axis?columnCamera.z:columnCamera.x;
        if (abs(direction[axis])<1.e-8)
        {
            if (origin<0 || origin>hi[axis]) return false;
        }
        else
        {
            float a=-origin/direction[axis], b=(hi[axis]-origin)/direction[axis];
            start=max(start,min(a,b)); end=min(end,max(a,b));
        }
    }
    return start<=end;
}

float SourceStep(float minimumDistance)
{
    uint lod=ColumnLOD(minimumDistance);
    if (columnGenerated) return columnGeneratedLevels[min(lod,columnBaseCount-1)].z;
    uint base=min(lod>6?lod-6:0,columnBaseCount-1);
    return columnHasDetail && lod<6?columnScale/(64u>>lod):columnScale*float(1u<<base);
}

float BatchStep(float radius, float2 direction, float multiplier)
{
    // Distance to the transformed local-Y line is a lower bound for ANY
    // reference height here. Also allow approaching a separate LOD origin
    // within the batch. Production retains the original fine sampling step;
    // the multiplier is only overridden by diagnostic shader variants.
    float3 up=normalize(mul(float4(0,1,0,0),columnWorld).xyz);
    float3 p=mul(float4(columnCamera.x+direction.x*radius,0,
        columnCamera.z+direction.y*radius,1),columnWorld).xyz-columnLODOrigin;
    float minimumDistance=length(p-up*dot(p,up));
    float step=max(max(SourceStep(minimumDistance)*0.5,radius/columnAngularScale),1.e-4);
    minimumDistance=max(0.0,minimumDistance-31*step*columnWorldScale);
    return multiplier*max(max(SourceStep(minimumDistance)*0.5,radius/columnAngularScale),1.e-4);
}

[numthreads(32,1,1)]
void CSMain(uint3 group:SV_GroupID, uint lane:SV_GroupIndex)
{
    uint x=group.x;
    float angle=columnAngles.x+(x+0.5)/columnSize.x*columnAngles.y;
    float2 direction=float2(cos(angle),sin(angle));
    float radius=columnStart,end=columnRadius;
    if (!ColumnInterval(direction,radius,end))
    {
        if (lane==0) columnStates[x]=uint4(columnSize.y,0,0,0);
        return; // Uniform for the entire group, before any group barrier.
    }
#ifdef VS64_COLUMN_FORCE_SHARED
    bool singleWave=false; // Diagnostic build exercises the portable fallback.
#else
    bool singleWave=WaveActiveCountBits(true)==32;
#endif
    waveLane[lane]=WaveGetLaneIndex();
    GroupMemoryBarrierWithGroupSync();
    uint horizon=columnSize.y, samples=0, queries=0, flags=0;
    uint firstRow=columnSize.y;
    uint2 run=uint2(columnSize.y,0);
    float previousRadius=radius,previousHeight=0;
    bool previousValid=false;
    // Column width does not change the radial sampling frequency.
    float multiplier=VS64_COLUMN_STEP_MULTIPLIER;

    [loop] for (uint batch=0;batch<65536;++batch)
    {
        float step=BatchStep(radius,direction,multiplier);
        float r=min(radius+lane*step,end);
        float2 coordinate=(columnCamera.xz+direction*r)/columnScale;
        uint lod; float originDistance;
        float3 slab;
        float canopy;
        float height=ColumnSurface(coordinate,lod,originDistance,slab,canopy);
        float drop=(columnGenerated&16)?PlanetDrop(direction*r,asfloat(columnGeneratedPadding.y)):0;
        height-=drop;
        samples+=32; // Includes clamped duplicate endpoints in the last batch.
        uint top=ProjectRow(height,r);
        if (ColumnOutsideLimit(originDistance)) top=columnSize.y;
        uint prefix=top, preceding, lastTop;
        float precedingHeight,lastHeight;
        if (singleWave)
        {
            // Inclusive prefix minimum of projected row indices = running
            // maximum elevation. Each lane owns only its newly exposed span.
            [unroll] for (uint offset=1;offset<32;offset*=2)
            {
                uint other=WaveReadLaneAt(prefix,waveLane[lane>=offset?lane-offset:lane]);
                prefix=min(prefix,other);
            }
            preceding=WaveReadLaneAt(prefix,waveLane[lane?lane-1:0]);
            lastTop=WaveReadLaneAt(prefix,waveLane[31]);
            precedingHeight=WaveReadLaneAt(height,waveLane[lane?lane-1:0]);
            lastHeight=WaveReadLaneAt(height,waveLane[31]);
        }
        else
        {
            // Portable fallback for hardware with waves smaller than a group.
            scanA[lane]=top; heights[lane]=height;
            GroupMemoryBarrierWithGroupSync();
            [unroll] for (uint offset=1;offset<32;offset*=2)
            {
                uint v=scanA[lane];
                if (lane>=offset) v=min(v,scanA[lane-offset]);
                scanB[lane]=v;
                GroupMemoryBarrierWithGroupSync();
                scanA[lane]=scanB[lane];
                GroupMemoryBarrierWithGroupSync();
            }
            prefix=scanA[lane]; preceding=scanA[lane?lane-1:0]; lastTop=scanA[31];
            precedingHeight=heights[lane?lane-1:0]; lastHeight=heights[31];
            GroupMemoryBarrierWithGroupSync();
        }
        uint spanEnd=lane?min(horizon,preceding):horizon;
        if(columnGenerated&32)
        {
            uint2 span=0;
            if(slab.x>slab.y && !ColumnOutsideLimit(originDistance))
                span=uint2(ProjectRow(slab.x-drop,r),min(spanEnd,ProjectRow(slab.y-drop,r)));
            PaintShelves(lane,singleWave,x,span,r,coordinate,lod,run,firstRow);
        }
        float beforeRadius=lane?min(radius+(lane-1)*step,end):previousRadius;
        float beforeHeight=lane?precedingHeight:(previousValid?previousHeight:height);
        ColumnPixel pixel;
        if (top<spanEnd)
        {
            pixel.gradient=r>beforeRadius?(height-beforeHeight)/(r-beforeRadius):0;
            pixel.intercept=height-pixel.gradient*r;
            pixel.radius=r;
            if(slab.z>0)
            {
                // Ledges below a crown have their own surface slope.
                pixel.color=0xfb69798du;
            }
            else if(slab.z<0) pixel.color=(WaterCode(9)<<24)|0x004c3619u;
            else if(firstRow<columnSize.y && pixel.gradient>3 && beforeHeight<columnSeaLevel+1)
                pixel.color=0xfc413b39u;
            // A projected rock wall can span a wet nearest texel and
            // a dry interpolated height. Never stretch reef color up it.
            else if((columnGenerated&8) && pixel.gradient>3 && canopy<.02 &&
                    height+drop>columnSeaLevel+.35 &&
                    columnWater[NonUniformResourceIndex(lod)].SampleLevel(columnLinear,GeneratedUV(coordinate,lod),0)<height+drop-.12)
                pixel.color=0xfd485663u;
            else pixel.color=ColumnColor(coordinate,lod,canopy);
        }
#if VS64_COLUMN_COOPERATIVE_FILL
        uint newHorizon=min(horizon,lastTop);
        if (horizon-newHorizon>=64)
        {
            // Large spans otherwise serialize a wave behind one lane's store
            // loop. Share those spans and distribute contiguous rows instead.
            spanPrefix[lane]=prefix;
            if (top<spanEnd) spanPixels[lane]=pixel;
            GroupMemoryBarrierWithGroupSync();
            [loop] for (uint row=newHorizon+lane;row<horizon;row+=32)
            {
                uint lo=0,hi=31;
                [unroll] for (uint search=0;search<5;++search)
                {
                    uint middle=(lo+hi)/2;
                    if (spanPrefix[middle]<=row) hi=middle;
                    else lo=middle+1;
                }
                if (row<firstRow || !RoofHit(row)) columnPixels[ColumnPixelIndex(x,row)]=spanPixels[lo];
            }
            GroupMemoryBarrierWithGroupSync();
        }
        else
#endif
        if (top<spanEnd)
            [loop] for (uint row=top;row<spanEnd;++row)
                if (row<firstRow || !RoofHit(row)) columnPixels[ColumnPixelIndex(x,row)]=pixel;
        horizon=min(horizon,lastTop);
        if (run.y>=horizon) horizon=min(horizon,run.x);
        float lastRadius=min(radius+31*step,end);
        previousRadius=lastRadius; previousHeight=lastHeight; previousValid=true;
        if (horizon==0 || lastRadius>=end) break; // Uniform across the group.

        // Cooperatively test skip distances. Choose the largest interval whose
        // maximum height cannot expose the next row. All prefix/wave operations
        // execute with every group lane active, outside divergent sample paths.
        float fineStep=BatchStep(lastRadius,direction,multiplier);
        float proposal=min(max(8*columnScale,lastRadius*0.25),end-lastRadius);
        float advance=proposal*exp2(-float(lane));
        bool queried=advance>fineStep*1.01, hidden=false;
        if (queried)
        {
            float2 a=(columnCamera.xz+direction*lastRadius)/columnScale;
            float2 b=(columnCamera.xz+direction*(lastRadius+advance))/columnScale;
            float upperDistance=(lastRadius+advance)*columnWorldScale+columnLODOffset;
            uint upperLOD=ColumnLOD(upperDistance);
            uint upperBase=min(upperLOD>6?upperLOD-6:0,columnBaseCount-1);
            float upper=ColumnMaximum(min(a,b),max(a,b),2*float(1u<<upperBase)+2);
            float slope=(upper-columnCamera.y)/(upper>=columnCamera.y?max(lastRadius,1.e-5):lastRadius+advance);
            float threshold=tan(columnAngles.w-(float(horizon)-0.5)/columnSize.y*(columnAngles.w-columnAngles.z));
            hidden=slope<threshold;
        }
        uint skip, queryCount;
        if (singleWave)
        {
            skip=WaveActiveMin(hidden?lane:32);
            queryCount=WaveActiveCountBits(queried);
        }
        else
        {
            scanA[lane]=hidden?lane:32; queryFlags[lane]=queried?1:0;
            GroupMemoryBarrierWithGroupSync();
            if (lane==0)
            {
                sharedSkip=32; sharedQueries=0;
                [unroll] for (uint i=0;i<32;++i)
                {
                    sharedSkip=min(sharedSkip,scanA[i]); sharedQueries+=queryFlags[i];
                }
            }
            GroupMemoryBarrierWithGroupSync();
            skip=sharedSkip; queryCount=sharedQueries;
            // Complete all shared reads before the next batch reuses storage.
            GroupMemoryBarrierWithGroupSync();
        }
        queries+=queryCount;
        float next=skip<32?proposal*exp2(-float(skip)):fineStep;
        radius=lastRadius+max(min(next,end-lastRadius),lastRadius*1.e-6);
        if (batch==65535) flags|=1;
    }
    if(firstRow<horizon)
    {
        for(uint row=firstRow+lane;row<horizon;row+=32)
            if(!RoofHit(row)) columnPixels[ColumnPixelIndex(x,row)]=(ColumnPixel)0;
        horizon=firstRow;
    }
    if (lane==0) columnStates[x]=uint4(horizon,samples,queries,flags);
}
