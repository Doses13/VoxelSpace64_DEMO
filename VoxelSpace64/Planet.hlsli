// Local tangent plane at the eye. The rationalized form retains centimeter
// precision near the origin, where R - sqrt(R*R - d*d) would cancel.
float PlanetDrop(float2 fromEye,float radius)
{
    if (radius<=0) return 0;
    float d2=dot(fromEye,fromEye);
    return d2/(radius+sqrt(max(0,radius*radius-d2)));
}
