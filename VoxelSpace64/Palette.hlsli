// One screen-space RGB332 conversion after the scene has been composited.
float3 DisplayColor(float3 color,uint2 pixel)
{
    static const uint bayer[16]={0,8,2,10,12,4,14,6,3,11,1,9,15,7,13,5};
    float threshold=(bayer[(pixel.x&3)+4*(pixel.y&3)]+.5)/16;
    const float3 steps=float3(7,7,3);
    return floor(saturate(color)*steps+threshold)/steps;
}
