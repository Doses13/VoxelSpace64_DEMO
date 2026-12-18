#pragma once
#include <DirectXMath.h>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace VS64::FloraModels
{
    // Order matches tools/bake_flora.cjs. Each cutout uses one 32px UV tile.
    enum Tile { Bark, Frond, Leaf, Hibiscus, Stem, Pollen, Fern, Grass, DryGrass, Shield, Wood, Bough, Count };
    constexpr int Side=32, Width=Side*Count;
    constexpr float Tau=6.283185307f;


    using P=DirectX::XMFLOAT3;
    inline P operator+(P a,P b) { return {a.x+b.x,a.y+b.y,a.z+b.z}; }
    inline P operator*(P a,float n) { return {a.x*n,a.y*n,a.z*n}; }
    inline P Radial(float angle,float radius,float y=0)
    {
        return {radius*std::cos(angle),y,radius*std::sin(angle)};
    }
    struct Vertex { P position; DirectX::XMFLOAT2 uv; P data; DirectX::XMFLOAT2 bend; };
    struct Builder
    {
        std::vector<Vertex> vertices;
        int model=0;
        // Rigid attachments inherit the displacement of their joint. Blade
        // flutter is zero at that joint and grows along the texture's V axis.
        float joint=-1;

        void Quad(P a,P b,P c,P d,Tile tile,float shade,float angle,float start=0,float end=1)
        {
            auto vertex=[&](P p,float u,float v) {
                float flex=tile==Frond?.17f : tile==Fern?.085f : tile==Leaf?.034f :
                    tile==Shield?.056f : tile==Bough?.105f : tile==Grass||tile==DryGrass?.08f : 0;
                return Vertex{p,{(tile*Side+.5f+u*(Side-1))/Width,(.5f+v*(Side-1))/Side},
                    {float(model),shade,angle},{joint<0?p.y:joint,flex*v*v}};
            };
            auto A=vertex(a,0,start), B=vertex(b,1,start), C=vertex(c,1,end), D=vertex(d,0,end);
            vertices.insert(vertices.end(),{A,B,C,A,C,D});
        }

        void Segment(P a,P b,float r,float s,int sides,Tile tile,float shade)
        {
            for(int j=0;j<sides;++j)
            {
                float angle=Tau*j/sides, next=Tau*(j+1)/sides;
                Quad(a+Radial(angle,r),a+Radial(next,r),b+Radial(next,s),b+Radial(angle,s),
                     tile,shade,(angle+next)*.5f);
            }
        }

        // One geodesic subdivision per icosahedron face, with flat facet light.
        // Map the husk to a compact patch of photographed bark.
        void Coconut(P center,float radius)
        {
            constexpr float g=1.618034f;
            constexpr P corners[]={{-1,g,0},{1,g,0},{-1,-g,0},{1,-g,0},
                {0,-1,g},{0,1,g},{0,-1,-g},{0,1,-g},{g,0,-1},{g,0,1},{-g,0,-1},{-g,0,1}};
            constexpr int faces[][3]={{0,11,5},{0,5,1},{0,1,7},{0,7,10},{0,10,11},
                {1,5,9},{5,11,4},{11,10,2},{10,7,6},{7,1,8},{3,9,4},{3,4,2},
                {3,2,6},{3,6,8},{3,8,9},{4,9,5},{2,4,11},{6,2,10},{8,6,7},{9,8,1}};
            auto unit=[](P v) { return v*(1/std::sqrt(v.x*v.x+v.y*v.y+v.z*v.z)); };
            auto triangle=[&](P a,P b,P c) {
                P n=unit(a+b+c);
                for(P v : {a,b,c})
                    vertices.push_back({center+v*radius,{(16+9*v.x+4*v.z)/Width,.48f+.28f*v.y},
                        {float(model),.67f+.29f*n.y,std::atan2(n.z,n.x)},{joint,0}});
            };
            for(auto& face:faces)
            {
                P a=unit(corners[face[0]]),b=unit(corners[face[1]]),c=unit(corners[face[2]]);
                P ab=unit(a+b),bc=unit(b+c),ca=unit(c+a);
                triangle(a,ab,ca); triangle(b,bc,ab); triangle(c,ca,bc); triangle(ab,bc,ca);
            }
        }

        // P01 coconut palm, upright and windswept forms. The bends are
        // geometry so a crown viewed edge-on or from above keeps its shape.
        void Palm(bool bent)
        {
            auto trunk=[&](float t) {
                return P{bent ? 4.7f*t*(1.7f-.7f*t) : .78f*t*t,
                    -.65f+(bent?8.6f:12.4f)*t,.42f*std::sin(4*t)};
            };
            auto radius=[](float t) {return .235f-.095f*t+.13f*std::pow(1-t,8.f);};
            for(int i=0;i<6;++i)
                Segment(trunk(i/6.f),trunk((i+1)/6.f),radius(i/6.f),radius((i+1)/6.f),6,Bark,.86f+.035f*i);
            const P crown=trunk(1);
            joint=crown.y;
            for(int i=0;i<16;++i)
            {
                float angle=i*2.39996f+(bent?.83f:0), level=i/15.f;
                float reach=3.35f+1.15f*std::sin(level*3.14f)-1.85f*level*level;
                float rise=-2.9f+5.9f*level;
                auto tip=[&](float t) {
                    return crown+Radial(angle,reach*t,rise*t+5.6f*t*(1-t));
                };
                P side=Radial(angle+Tau/4,1.02f-.28f*level,.21f*std::sin(i*2.f));
                for(int j=0;j<4;++j)
                {
                    float u=j*.25f,v=u+.25f;
                    float start=j==0?.04f:1;
                    Quad(tip(u)+side*(-start),tip(u)+side*start,tip(v)+side,tip(v)+side*(-1),
                         Frond,.59f+.48f*level,angle,u,v);
                }
            }
            for(int i=0;i<5;i++)
            {
                P p=crown+Radial(i*Tau/5,.306f,-.18f-.11f*(i%2));
                Coconut(p,.177f+.012f*(i%3));
            }
            joint=-1;
        }

        // Stilt-root mangrove and a taller forest tree. Point-sampled
        // branch cards occupy different planes around each branch tip.
        void Canopy(bool mangrove)
        {
            const float h=mangrove?3.1f:9.f;
            const float size=mangrove?1.72f:3.25f;
            P fork={.26f,h*.65f,0};
            if(mangrove)
                for(int i=0;i<6;i++)
                {
                    float a=i*Tau/6+.24f*std::sin(i*4.f);
                    P elbow=Radial(a,.82f+.24f*std::sin(i*2.f),.8f+.28f*std::cos(i*3.f));
                    Segment(Radial(a+.26f,1.57f+.45f*std::cos(i*4.f),-.58f),elbow,.055f,.095f,4,Wood,.62f);
                    Segment(elbow,fork,.095f,.135f,4,Wood,.7f);
                }
            Segment({0,mangrove?-.36f:-1.2f,0},fork,size*.145f,size*.09f,6,Wood,.74f);
            for(int i=0;i<7;i++)
            {
                float a=2.4f*i, tier=i/6.f;
                P end=fork+Radial(a,size*(1.11f-.96f*tier+.24f*std::sin(i*3.8f)),
                    h*(.24f+.38f*tier+.09f*std::cos(i*4.f)));
                Segment(fork,end,.09f*size,.033f*size,4,Wood,.72f);
                joint=end.y;
                for(int j=0;j<5;j++)
                {
                    float phi=a+Tau*j/5;
                    P side=Radial(phi+Tau/4,size*.92f);
                    P base=end+Radial(phi,-size*.31f,-size*.27f);
                    P top=end+Radial(phi,size*.95f,size*(.5f+.55f*(j%2)));
                    Quad(base+side*(-1),base+side,top+side,top+side*(-1),Bough,
                        .91f+.46f*tier+.13f*(j%2),phi);
                }
                joint=-1;
            }
        }

        void Rosette(Tile blade,float height)
        {
            bool tree=height>0;
            float size=tree?2.46f:blade==Fern?.84f:1.1f;
            if(tree) Segment({0,-.75f,0},{0,height,0},.245f,.18f,6,Wood,.64f);
            joint=height;
            for(int i=0;i<11;i++)
            {
                float a=i*2.4f,t=i*.1f;
                float reach=size*(1.03f-.67f*t);
                float rise=size*((tree?-.52f:.06f)+1.12f*t);
                P root={0,tree?height:-.10f,0};
                P mid=root+Radial(a,reach*.46f,.5f*rise+.43f*size);
                P tip=root+Radial(a,reach,rise);
                P side=Radial(a+Tau/4,size*(blade==Fern?.21f:.41f),.09f*size);
                float shade=1.06f+.75f*t;
                Quad(root+side*(-.1f),root+side*.1f,mid+side,mid+side*(-1),blade,shade,a,0,.5f);
                Quad(mid+side*(-1),mid+side,tip+side,tip+side*(-1),blade,shade,a,.5f,1);
            }
            joint=-1;
        }

        void Tuft(bool dry)
        {
            joint=0;
            // Narrow overlapping blades keep their roots coherent up close.
            for(int j=0;j<21;j++)
            {
                float a=2.4f*j, extent=(j+1)/21.f;
                P side=Radial(a+Tau/4,.052f);
                P base=Radial(a,.14f*extent,-.17f);
                P tip=Radial(a,.64f*extent,.86f-.47f*extent+.11f*std::sin(j*7.f));
                P mid=base*.55f+tip*.45f+P{0,.13f,0};
                auto tile=dry?DryGrass:Grass;
                Quad(base+side*(-1),base+side,mid+side*.74f,mid+side*(-.74f),tile,.86f,a,0,.5f);
                Quad(mid+side*(-.74f),mid+side*.74f,tip,tip,tile,1.25f,a,.5f,1);
            }
            joint=-1;
        }

        // P02 orange hibiscus. Broad, folded leaves surround three blooms
        // facing different directions, each with a projecting stamen.
        void Shrub()
        {
            for(int i=0;i<6;++i)
            {
                float angle=2.39996f*i;
                P root={0,-.32f,0}, top=Radial(angle,.34f,.89f+.23f*std::sin(i*4.f));
                Segment(root,top,.037f,.017f,3,Stem,1);
                for(int j=0;j<4;++j)
                {
                    float t=.48f+.16f*j, a=angle+(j%2?1.14f:-1.14f);
                    P base=root*(1-t)+top*t, mid=base+Radial(a,.26f,.26f);
                    joint=base.y;
                    P tip=base+Radial(a,.57f,-.13f+j*.11f), side=Radial(a+Tau/4,.24f,.05f);
                    Quad(base+side*(-.32f),base+side*.32f,mid+side,mid+side*(-1),Leaf,1.04f+.13f*j,a,0,.5f);
                    Quad(mid+side*(-1),mid+side,tip+side,tip+side*(-1),Leaf,1.04f+.13f*j,a,.5f,1);
                    joint=-1;
                }
                if(i>=3) continue;
                joint=top.y;
                P across=Radial(angle+Tau/4,.245f), up=Radial(angle,-.145f,.20f);
                P center=top+up*.86f;
                Quad(center+across*(-1)+up*(-1),center+across+up*(-1),center+across+up,
                     center+across*(-1)+up,Hibiscus,1.14f,angle);
                P point=center+Radial(angle,.13f,.125f);
                Segment(center,point,.014f,.011f,3,Pollen,1.18f);
                Segment(point,point+P{0,.052f,0},.029f,.022f,4,Pollen,1.35f);
                joint=-1;
            }
        }
    };
}
