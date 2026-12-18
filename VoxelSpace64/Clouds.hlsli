// A horizontally repeating volume stored in a 2D atlas. One wrapped guard
// row per side keeps bilinear filtering inside each horizontal slice.
static const uint CloudSide=256, Rows=CloudSide+2, Layers=40;
static const float Cell=64, Period=Cell*CloudSide, CloudBase=2700;
uint CloudIndex(uint3 p)
{
    return p.x+CloudSide*(p.y+Rows*p.z);
}
float2 CloudUV(float2 xz,float slice)
{
    return float2(xz.x,(frac(xz.y)*CloudSide+1+Rows*slice)/(Rows*(Layers+1)));
}
