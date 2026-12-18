#include "pch.h"
#include "voxelTerrain.h"
#include "terrainGenerator.h"
#include <cmath>
#include <algorithm>

std::optional<VS64::TerrainGroundSample> VS64::VoxelTerrain::sampleGround(WorldPosition position) const
{
    if(std::abs(transform.rotation.x)>1.e-5f || std::abs(transform.rotation.z)>1.e-5f)return {};
    position.Normalize(); const auto terrainPosition=transform.GetWorldPosition();
    const auto delta=position.Difference(terrainPosition);
    DirectX::XMFLOAT4X4 matrix;
    DirectX::XMStoreFloat4x4(&matrix,DirectX::XMMatrixScaling(transform.scale.x,transform.scale.y,transform.scale.z)*
        DirectX::XMMatrixRotationY(transform.rotation.y));
    const double a=matrix._11,b=matrix._13,c=matrix._31,d=matrix._33;
    const double determinant=a*d-b*c;
    if(!std::isfinite(determinant) || determinant==0)return {};
    const double x=(delta.x*d-delta.z*c)/determinant,z=(delta.z*a-delta.x*b)/determinant;
    BaseHeightSample sample;
    if(m_generator)
    {
        const auto result=m_generator->getBaseMapCache().sample(x,z);
        if(!result)return {};
        sample=*result;
    }
    else
    {
        if(!m_width || !m_height || m_heightmap.size()!=size_t(m_width)*m_height)return {};
        double tx=x/m_scale,tz=z/m_scale;
        if(!m_tiling && (tx<0 || tz<0 || tx>m_width-1 || tz>m_height-1))return {};
        auto coordinate=[&](double value,uint32_t side) {
            return m_tiling?value-std::floor(value/side)*side:std::clamp(value,0.0,double(side-1));
        };
        tx=coordinate(tx,m_width);tz=coordinate(tz,m_height);
        const auto ix=uint32_t(std::floor(tx)),iz=uint32_t(std::floor(tz));
        const auto nx=m_tiling?(ix+1)%m_width:std::min(ix+1,m_width-1);
        const auto nz=m_tiling?(iz+1)%m_height:std::min(iz+1,m_height-1);
        const double fx=tx-ix,fz=tz-iz;
        const double h00=m_heightmap[size_t(iz)*m_width+ix]*m_height_scale;
        const double h10=m_heightmap[size_t(iz)*m_width+nx]*m_height_scale;
        const double h01=m_heightmap[size_t(nz)*m_width+ix]*m_height_scale;
        const double h11=m_heightmap[size_t(nz)*m_width+nx]*m_height_scale;
        sample={float((h00+(h10-h00)*fx)*(1-fz)+(h01+(h11-h01)*fx)*fz),
            {float(((h10-h00)*(1-fz)+(h11-h01)*fz)/m_scale),float(((h01-h00)*(1-fx)+(h11-h10)*fx)/m_scale)}};
    }
    const double hx=sample.gradient.x*transform.scale.y,hz=sample.gradient.y*transform.scale.y;
    DirectX::XMFLOAT3 normal;
    DirectX::XMStoreFloat3(&normal,DirectX::XMVector3Normalize(DirectX::XMVectorSet(
        float(-(hx*d-hz*b)/determinant),1,float(-(hz*a-hx*c)/determinant),0)));
    position.local.y=terrainPosition.local.y+sample.height*transform.scale.y;
    return TerrainGroundSample{position,normal};
}
