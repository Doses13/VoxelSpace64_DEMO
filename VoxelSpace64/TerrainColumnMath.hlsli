#ifndef VS64_COLUMN_MATH
#define VS64_COLUMN_MATH

// Compile-time experiments; benchmark overrides these without new game settings.
#ifndef VS64_COLUMN_LOD_BITS
#define VS64_COLUMN_LOD_BITS 0
#endif
#ifndef VS64_COLUMN_FAST_ANGLES
#define VS64_COLUMN_FAST_ANGLES 0
#endif
#ifndef VS64_COLUMN_MAJOR
#define VS64_COLUMN_MAJOR 1
#endif
#ifndef VS64_COLUMN_STEP_MULTIPLIER
#define VS64_COLUMN_STEP_MULTIPLIER 1.0
#endif
#ifndef VS64_COLUMN_COOPERATIVE_FILL
#define VS64_COLUMN_COOPERATIVE_FILL 0
#endif

uint ColumnPixelIndex(uint x,uint row)
{
#if VS64_COLUMN_MAJOR
    return x*columnSize.y+row;
#else
    return row*columnSize.x+x;
#endif
}

uint ColumnCeilLog2(float ratio)
{
    uint bits=asuint(max(ratio,1.0));
    return (bits>>23)-127u+((bits&0x7fffffu)!=0?1u:0u);
}

uint ColumnLOD(float distance)
{
#if VS64_COLUMN_LOD_BITS
    return ColumnCeilLog2(distance/columnLOD0);
#else
    return uint(max(0.0,ceil(log2(max(distance/columnLOD0,1.0)))));
#endif
}

bool ColumnOutsideLimit(float distanceMetric)
{
#if VS64_COLUMN_LOD_BITS
    return columnLimit>0 && distanceMetric>=columnLimit*columnLimit;
#else
    return columnLimit>0 && distanceMetric>=columnLimit;
#endif
}

float ColumnAngle(float y,float x)
{
#if VS64_COLUMN_FAST_ANGLES
    float ax=abs(x),ay=abs(y);
    float a=min(ax,ay)/max(max(ax,ay),1.e-20),s=a*a;
    // Least-squares polynomial fitted to atan(a)/a on [0,1]. Sampled max
    // angular error is approximately 7e-5 radians; no texture lookup required.
    float angle=(((((0.02547929*s-0.09482229)*s+0.18680539)*s-0.33197233)*s+0.99997697)*a);
    angle=ay>ax?1.57079632679-angle:angle;
    angle=x<0?3.14159265359-angle:angle;
    return y<0?-angle:angle;
#else
    return atan2(y,x);
#endif
}
#endif
