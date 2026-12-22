#pragma once
#include "floraModels.h"
#include <algorithm>
#include <limits>

namespace VS64::FloraModels
{
    // Rows are model, then elevation. Each row contains a turntable.
    // FloraVS uses the same basis and ordering to select a single cutout.
    constexpr int FirstCard=34, Views=12, Tilts=5, Resolution=64;
    // Group cards by layer, in source-ID order. Flower 26 has a second
    // capture for blue petals immediately after the pink one.
    constexpr int CardSources[]={0,1,3,4,5,20,21,22,10,2,6,7,33,23,24,25,26,26};
    constexpr int BlueCard=17;
    static_assert(CardSources[BlueCard]==26 && CardSources[BlueCard-1]==26);
    constexpr int CardCount=sizeof(CardSources)/sizeof(int);
    constexpr int SheetWidth=Views*Resolution, SheetHeight=CardCount*Tilts*Resolution;
    using Sheet=std::vector<uint32_t>;

    inline float Dot(P a,P b) { return a.x*b.x+a.y*b.y+a.z*b.z; }

    // Rasterize the same textured triangles once at flora initialization.
    // Two samples per axis preserve partial coverage of thin fronds.
    inline void BakeCard(Builder& mesh,int card,size_t start,size_t count,
                         const uint32_t* atlas,Sheet& sheet)
    {
        constexpr int N=2*Resolution;
        const auto* verts=mesh.vertices.data()+start;
        // Pack forms across the sheet to keep both axes under 16,384.
        const int stride=int(sheet.size()/SheetHeight);
        float low=0,high=0;
        for(size_t i=0;i<count;i++)
        {
            low=std::min(low,verts[i].position.y);
            high=std::max(high,verts[i].position.y);
        }
        // Hang the cutout in front of the rock, along local +X (downhill).
        const P center={CardSources[card]==10 ? 2.75f : 0.f,(low+high)*.5f,0};
        float radius=0;
        for(size_t i=0;i<count;i++)
        {
            P q=verts[i].position+center*(-1);
            radius=std::max(radius,std::sqrt(Dot(q,q)));
        }
        radius*=1.025f;
        std::vector<float> depth(N*N);
        std::vector<P> color(N*N);
        std::vector<P> pos(count);
        for(int tilt=0;tilt<Tilts;tilt++)
        for(int view=0;view<Views;view++)
        {
            const float yaw=Tau*view/Views, angle=(tilt-1)*Tau/12;
            P right=Radial(yaw,1);
            P up=Radial(yaw+Tau/4,std::sin(angle),std::cos(angle));
            P eye=Radial(yaw+Tau/4,-std::cos(angle),std::sin(angle));
            std::fill(depth.begin(),depth.end(),-std::numeric_limits<float>::infinity());
            for(size_t i=0;i<count;i++)
            {
                const P q=verts[i].position+center*(-1);
                pos[i]={(1+Dot(q,right)/radius)*(N/2),(1-Dot(q,up)/radius)*(N/2),Dot(q,eye)};
            }
            for(size_t i=0;i<count;i+=3)
            {
                const auto& a=pos[i];
                const P b=pos[i+1]+a*(-1), c=pos[i+2]+a*(-1);
                const float det=b.x*c.y-b.y*c.x;
                if(std::abs(det)<1.e-6f) continue;
                const auto* tri=verts+i;
                const int x0=int(a.x+std::min({0.f,b.x,c.x})), x1=int(a.x+std::max({0.f,b.x,c.x}));
                const int y0=int(a.y+std::min({0.f,b.y,c.y})), y1=int(a.y+std::max({0.f,b.y,c.y}));
                for(int y=y0;y<=y1;y++)
                for(int x=x0;x<=x1;x++)
                {
                    float dx=x+.5f-a.x,dy=y+.5f-a.y;
                    float u=(dx*c.y-dy*c.x)/det, v=(dy*b.x-dx*b.y)/det,w=1-u-v;
                    if(u<0 || v<0 || w<0) continue;
                    const int j=y*N+x;
                    float z=a.z+b.z*u+c.z*v;
                    if(z<=depth[j]) continue;
                    int tx=int(Width*(tri[0].uv.x*w+tri[1].uv.x*u+tri[2].uv.x*v));
                    int ty=int(Side*(tri[0].uv.y*w+tri[1].uv.y*u+tri[2].uv.y*v));
                    uint32_t pixel=atlas[ty*Width+tx];
                    if((pixel>>24)<128) continue;
                    depth[j]=z;
                    P sample{float(pixel&255),float(pixel>>8&255),float(pixel>>16&255)};
                    // Match the photographed petal treatment in FloraVS/PS.
                    if(tx/Side==Petal)
                        sample=(card==BlueCard ? P{.19f,.65f,1.85f} : P{1.57f,.22f,.81f})*sample.x;
                    if(tx/Side==SwissCheese) sample=P{1,1,1}*sample.y;
                    color[j]=sample*tri->data.y;
                }
            }
            for(int y=0;y<N;y+=2)
            for(int x=0;x<N;x+=2)
            {
                int hits=0;
                P rgb{};
                for(int j:{0,1,N,N+1})
                {
                    const int s=y*N+x+j;
                    if(std::isfinite(depth[s])) { rgb=rgb+color[s]; ++hits; }
                }
                if(!hits) continue;
                auto channel=[&](float f){return uint32_t(std::min(255.f,f/hits+.5f));};
                int row=(card*Tilts+tilt)*Resolution+y/2;
                sheet[row*stride+mesh.form*SheetWidth+view*Resolution+x/2]=channel(rgb.x)|(channel(rgb.y)<<8)|
                    (channel(rgb.z)<<16)|(uint32_t(hits*255/4)<<24);
            }
        }
        // Reuse the vertex stream. Position stores corner signs and pivot
        // height, UV stores extent and sheet row, bend.x the downhill offset
        // and data.z the source ID.
        auto corner=[&](float x,float y) {
            return Vertex{{x,y,center.y},{radius,float(card)},
                          {float(mesh.model),1,float(CardSources[card])},{center.x,0}};
        };
        auto a=corner(-1,-1),b=corner(1,-1),c=corner(1,1),d=corner(-1,1);
        mesh.vertices.insert(mesh.vertices.end(),{a,b,c,a,c,d});
    }
}
