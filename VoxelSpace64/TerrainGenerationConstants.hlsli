#ifndef VS64_GENERATION_CONSTANTS
#define VS64_GENERATION_CONSTANTS
// Match GenerationConstants in terrainGeneration.cpp.
cbuffer Generation : register(b0)
{
    uint2 outputSize; int2 sampleOrigin;
    uint sampleStep; uint worldSeed; uint rowPitch; uint padding;
    float lod0Spacing; float seaLevel; float islandSpacing; float minRadius;
    float maxRadius; float islandHeight; float seaFloorDepth; float shorePower;
    float coastDistortion; float hills; float detailHeight; float detailWavelength;
    float beachHeight; float snowHeight; float rockSlope; float colorVariation;
    float4 seabedColor, sandColor, grassColor, rockColor, snowColor;
    float landCoverage, chainLength, chainBend, domainWarp;
    float ridgeStrength, erosionStrength, cliffStrength, terraceStrength;
    float volcanoChance, craterDepth, pathStrength, fantasyStrength;
    float heightVariation, islandElongation, erosionScale, macroVariation;
    float shoreBlend, vegetationScale, lushness, reliefShading;
    float4 dirtColor, shallowColor, cliffColor;
    uint detailCount, detailMip, detailOffset, detailPadding;
    float beachWidth, beachSlope, coveStrength, coastVariation;
    float lakeChance, lakeMinIslandRadius, lakeMinRadius, lakeMaxRadius;
    float lakeDepth, lakeElevationMin, lakeElevationMax, heightSizePower;
};

#include "TerrainBiomes.hlsli"
float Fractal(float2 p, uint salt)
{
    return (Noise(p,salt) + 0.5*Noise(p*2,salt+1) + 0.25*Noise(p*4,salt+2)) / 1.75;
}
// Analytic derivatives damp fine octaves on steep accumulated slopes.
// Erosion-inspired shaping, rather than a time-stepped water simulation.
float3 NoiseD(float2 p,uint salt)
{
    int2 cell=int2(floor(p)); float2 f=frac(p);
    float2 u=f*f*(3-2*f),du=6*f*(1-f);
    float a=Random(cell,salt),b=Random(cell+int2(1,0),salt);
    float c=Random(cell+int2(0,1),salt),d=Random(cell+1,salt);
    return float3(lerp(lerp(a,b,u.x),lerp(c,d,u.x),u.y)*2-1,
        2*du*float2(lerp(b-a,d-c,u.y),lerp(c-a,d-b,u.x)));
}
float ErodedNoise(float2 p,uint salt)
{
    float sum=0,amplitude=.5,weight=0; float2 derivative=0;
    [unroll] for(uint octave=0;octave<5;++octave)
    {
        float3 n=NoiseD(p,salt+octave); derivative+=n.yz;
        sum+=amplitude*n.x/(1+erosionStrength*dot(derivative,derivative));
        weight+=amplitude; amplitude*=.5;
        p=mul(float2x2(.8,-.6,.6,.8),p)*2.03+17.3;
    }
    return sum/weight;
}
float2 WorldPosition(uint2 pixel)
{
    // Base feedback is a fixed 1m grid, independent of visual LOD density.
    if(padding&2) return float2(sampleOrigin+int2(pixel));
    // Form the common integer coordinate before converting to float, so shared
    // samples in independent chunks/LODs evaluate at the same position.
    return float2(sampleOrigin + int2(pixel * sampleStep)) * lod0Spacing;
}
#endif
