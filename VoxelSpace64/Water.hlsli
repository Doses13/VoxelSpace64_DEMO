// Integer wave counts per 256 m keep the phases continuous across 1024 m rebases.
float3 WavePhase(float2 p,float t)
{
    return float3(dot(p,float2(13,8)),dot(p,float2(-8,31)),dot(p,float2(49,21)))
        * (6.2831853/256) - t*float3(1.42,2.13,2.8);
}
float WaterHeight(float2 p,float bed,float plane,float sea,float t,float spacing)
{
    float depth=plane-bed;
    if (depth<=0 || spacing>=6) return max(plane,bed);
    float3 waves=sin(WavePhase(p,t));
    float3 amplitude=float3(.10,.045,.021)*(1-smoothstep(float3(2,.8,.4),float3(6,3,1.5),spacing));
    return plane+dot(waves,amplitude)*smoothstep(0,1.1,depth)*(plane>sea+.01?.34:1);
}
// Temporary framebuffer alpha contains a depth code for the lighting pass.
// 255 is dry. Square-root encoding spends more precision on the swash zone.
uint WaterCode(float depth)
{
    return depth<=0 ? 255u : uint(round(min(250,sqrt(depth)*40)));
}
