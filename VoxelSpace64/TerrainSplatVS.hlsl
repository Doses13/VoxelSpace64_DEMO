#include "TerrainConstants.hlsli"
#include "Planet.hlsli"
#include "TerrainSampling.hlsli"
struct VertexOutput { float4 position : SV_POSITION; nointerpolation float4 color : COLOR0; };
VertexOutput VSMain(uint vertexID : SV_VertexID, uint instanceID : SV_InstanceID)
{
    static const float2 corners[4] = {
        float2(-.5,-.5),float2(-.5,.5),float2(.5,-.5),float2(.5,.5)
    };
    uint2 grid = uint2(instanceID%gridSize.x,instanceID/gridSize.x);
    if (blockWidth != 0)
        grid.x = ((packedColumns >> (3*(grid.x/blockWidth))) & 7)*blockWidth + grid.x%blockWidth;
    VertexOutput output;
    output.color = 0;
    output.position = float4(0,0,-1,1);
    if (blockWidth != 0 && grid.x >= fullWidth) return output;
    float2 localCoordinate = gridOrigin+float2(grid)*sampleStep;
    // Loaded maps use a reduced map-period offset. Generated texture origins
    // are already expressed relative to this terrain drawing frame.
    float2 coordinate = localCoordinate+((generated&1)?float2(0,0):sourceOrigin);
    float reference = ReferenceAt(coordinate);
    float3 position = float3(localCoordinate.x*horizontalScale,reference,localCoordinate.y*horizontalScale);
    float3 delta = mul(float4(position,1),world).xyz-lodOriginWorld;
    float distanceSquared = dot(delta,delta);
    if (distanceSquared < innerRadius*innerRadius || distanceSquared >= outerRadius*outerRadius) return output;
    if (!(generated&1)) position.y = HeightAt(coordinate);
    // Keep the LOD distance in the original unsagged sampling frame.
    if (generated&16) position.y-=PlanetDrop(position.xz-asfloat(mapSize),asfloat(tileSize));
    float4 clip = mul(float4(position,1),worldViewProjection);
    float halfWidth = splatSizePixels/viewportSize.x;
    float halfHeight = splatSizePixels/viewportSize.y;
    if ((generated&4) && clip.w>0)
    {
        // Once sampling reaches two centers per texel axis, enlarge the square
        // to its projected lattice footprint instead of subdividing further.
        float halfStep=sampleStep*horizontalScale*.5;
        float4 dx=halfStep*worldViewProjection[0],dz=halfStep*worldViewProjection[2];
        float2 center=clip.xy/clip.w;
        float minW=clip.w-abs(dx.w)-abs(dz.w);
        float2 reach=minW>0?(abs(dx.xy-center*dx.w)+abs(dz.xy-center*dz.w))/minW:float2(2,2);
        halfWidth=max(halfWidth,min(reach.x,2));
        halfHeight=max(halfHeight,min(reach.y,2));
    }
    if (clip.w <= 0 || clip.z < 0 || clip.z > clip.w || abs(clip.x) > clip.w*(1+halfWidth)
        || clip.y < clip.w*(-1-halfHeight)) return output;
    uint color = ColorAt(coordinate);
    output.color = float4(color&255,(color>>8)&255,(color>>16)&255,color>>24)/255.0;
    float centerY = clip.y/clip.w;
    float y = centerY+corners[vertexID].y*halfHeight*2;
    if (corners[vertexID].y < 0)
    {
        // The texture stores a local vertical reach, not camera-dependent pixels.
        // Only the bottom moves: the top remains the original square's top.
        float reach = DownwardReach(coordinate,(generated&1)?reference:position.y);
        if(generated&16) reach+=sampleStep*length(position.xz-asfloat(mapSize))/asfloat(tileSize);
        float4 lower = mul(float4(position-float3(0,reach,0),1),worldViewProjection);
        float extra = lower.w > 0 ? abs(lower.y/lower.w-centerY) : centerY+1+halfHeight;
        y -= clamp(extra,0.0,max(0.0,centerY+1+halfHeight));
    }
    clip.x += corners[vertexID].x*halfWidth*2*clip.w;
    clip.y = y*clip.w;
    output.position = clip;
    return output;
}
