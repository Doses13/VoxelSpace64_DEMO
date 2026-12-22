#pragma once
#include <DirectXMath.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace VS64::FloraModels
{
    // Order matches tools/bake_flora.cjs. Each cutout uses one 32px UV tile.
    enum Tile { Bark, Frond, Leaf, Hibiscus, Stem, Pollen, Fern, Grass, DryGrass, Shield, Wood, Bough, Rock, Peel, Fan, Petal, Gold, WideFern, SplitLeaf, Rind, MangoSkin, SwissCheese, Count };
    constexpr int Side=32, Width=Side*Count;
    constexpr int FileWidth=Side*SwissCheese;
    constexpr float Tau=6.283185307f;

    // Reuse the scanned Calathea leaf for its rib and vein detail. Only the
    // cutout changes. Keep the original photo strip and bake tool compatible.
    inline void ExpandAtlas(const uint32_t* photos,uint32_t* atlas)
    {
        // Half of a heart-shaped blade, from the petiole to the tip.
        // Open sinuses and enclosed holes span several nearest texels.
        static constexpr const char* rows[]={
            "    ######      ","  #########     "," ###########    "," ###########   #",
            "############# ##","  ##############","    ######### ##","###    #####  ##",
            "######    ##  ##","#########    ###","############ ###","  ##############",
            "    ######### ##","###     ####  ##","######    ## ###","#########   ####",
            "  ##############","     ###########"," ##     ##### ##"," ######    #  ##",
            "  #######   ####","   #############","      ##########","   ##    #######",
            "    ####   #####","     #####  ####","      ##########","        ########",
            "          ######","            ####","             ###","               #"
        };
        static_assert(std::size(rows)==Side);
        for(int y=0;y<Side;++y)
        {
            auto* row=atlas+y*Width;
            for(int x=0;x<FileWidth;++x) row[x]=photos[y*FileWidth+x];
            for(int x=0;x<Side;++x)
            {
                int i=x<16?x:31-x;
                int j=y+(x>16 && y>3 && y<26 ? 1 : 0);
                int sy=4+y*23/31;
                int sx=16+(x-16)*(y<4 || y>24 ? 7 : 10)/16;
                uint32_t rgb=photos[sy*FileWidth+Shield*Side+sx]&0xffffff;
                row[FileWidth+x]=rgb|(rows[j][i]=='#' ? 0xff000000u : 0);
            }
        }
    }

    using P=DirectX::XMFLOAT3;
    inline P operator+(P a,P b) { return {a.x+b.x,a.y+b.y,a.z+b.z}; }
    inline P operator*(P a,float n) { return {a.x*n,a.y*n,a.z*n}; }
    inline P Radial(float angle,float radius,float y=0)
    {
        return {radius*std::cos(angle),y,radius*std::sin(angle)};
    }
    struct Vertex { P position; DirectX::XMFLOAT2 uv; P data; DirectX::XMFLOAT2 bend; };
    // Shared by all instances. The second joint rotates around an actual
    // mesh edge so its two endpoints also belong to the parent segment.
    struct LeafRig
    {
        P root; float flex;
        P tip; float wind;
        P pivot; float reach;
        P axis; float phase;
    };
    static_assert(sizeof(LeafRig)==64);
    struct Builder
    {
        std::vector<Vertex> vertices;
        int model=0;
        // Zero retains the classic mesh. Other forms vary branching and
        // leaf habit from upright to spreading, including the proxies.
        int form=0;
        int Habit() const { return form==1 ? -1 : form==2 ? 1 : 0; }
        struct StemShape { P a,b; float radius; };
        std::vector<StemShape> stems;
        std::vector<LeafRig> rigs;

        // A zero binding is rigid, including every fruit and thick stem.
        // Assign whole triangles. No blending between different rotations.
        void Bind(size_t begin,P root,P tip,float flex,float wind,size_t fold=0)
        {
            P pivot=(root+tip)*.5f, axis{};
            auto length=[](P p) {return std::sqrt(p.x*p.x+p.y*p.y+p.z*p.z);};
            if(fold)
            {
                P a=vertices[fold].position,b=vertices[fold+1].position;
                pivot=(a+b)*.5f;
                axis=(b+a*(-1))*.5f;
            }
            float reach=length(pivot+root*(-1))+length(tip+pivot*(-1));
            rigs.push_back({root,flex,tip,wind,pivot,reach,axis,vertices[begin].data.z});
            for(size_t i=begin;i<vertices.size();++i)
                vertices[i].bend={float(rigs.size()),fold && i>=fold ? 1.f : 0.f};
        }

        // A strip uses six vertices per quad, with two copies of the
        // shared edge. One hinge halfway along is enough at this scale.
        void RigStrip(size_t begin,float flex,float wind)
        {
            const size_t quads=(vertices.size()-begin)/6;
            const auto* v=vertices.data()+begin;
            P root=(v[0].position+v[1].position)*.5f;
            P tip=(v[6*quads-1].position+v[6*quads-2].position)*.5f;
            Bind(begin,root,tip,flex,wind,quads>1 ? begin+6*(quads/2) : 0);
        }

        void Quad(P a,P b,P c,P d,Tile tile,float shade,float angle,float start=0,float end=1)
        {
            auto vertex=[&](P p,float u,float v) {
                return Vertex{p,{(tile*Side+.5f+u*(Side-1))/Width,(.5f+v*(Side-1))/Side},
                    {float(model),shade,angle},{0,0}};
            };
            auto A=vertex(a,0,start), B=vertex(b,1,start), C=vertex(c,1,end), D=vertex(d,0,end);
            vertices.insert(vertices.end(),{A,B,C,A,C,D});
        }

        void Segment(P a,P b,float r,float s,int sides,Tile tile,float shade,float start=0,float end=1)
        {
            if((model<=1 || (model>=3 && model<=5) || model==20 || model==22)
                && (tile==Bark || tile==Wood || tile==Stem) && r>=.055f)
                stems.push_back({a,b,(r+s)*.5f});
            for(int j=0;j<sides;++j)
            {
                float angle=Tau*j/sides, next=Tau*(j+1)/sides;
                Quad(a+Radial(angle,r),a+Radial(next,r),b+Radial(next,s),b+Radial(angle,s),
                     tile,shade,(angle+next)*.5f,start,end);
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
                        {float(model),.67f+.29f*n.y,std::atan2(n.z,n.x)},{0,0}});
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
        void Palm(bool bent,bool distant=false)
        {
            auto trunk=[&](float t) {
                return P{bent ? (4.7f+.84f*Habit())*t*(1.7f-.7f*t) : (.78f+1.04f*Habit())*t*t,
                    -.65f+(bent?8.6f:12.4f)*t*(1-.1f*Habit()),.42f*std::sin((4+Habit())*t)};
            };
            auto radius=[](float t) {return .235f-.095f*t+.13f*std::pow(1-t,8.f);};
            int sections=distant?2:6;
            for(int i=0;i<sections;++i)
            {
                float u=float(i)/sections,v=float(i+1)/sections;
                Segment(trunk(u),trunk(v),radius(u),radius(v),distant?3:6,Bark,.86f+.21f*u);
            }
            const P crown=trunk(1);
            for(int i=0;i<16+3*Habit();++i)
            {
                float angle=i*2.39996f+(bent?.83f:0), level=i/(15.f+3*Habit());
                float reach=3.35f+1.15f*std::sin(level*3.14f)-1.85f*level*level;
                reach*=1+.12f*Habit();
                float rise=-2.9f+5.9f*level-.58f*Habit();
                auto tip=[&](float t) {
                    return crown+Radial(angle,reach*t,rise*t+5.6f*t*(1-t));
                };
                P side=Radial(angle+Tau/4,1.02f-.28f*level,.21f*std::sin(i*2.f));
                int strips=distant?2:4;
                size_t begin=vertices.size();
                for(int j=0;j<strips;++j)
                {
                    float u=float(j)/strips,v=float(j+1)/strips;
                    float start=j==0?.04f:1;
                    Quad(tip(u)+side*(-start),tip(u)+side*start,tip(v)+side,tip(v)+side*(-1),
                         Frond,.59f+.48f*level,angle,u,v);
                }
                RigStrip(begin,.48f,.039f);
            }
            if(!distant) for(int i=0;i<5;i++)
            {
                P p=crown+Radial(i*Tau/5,.306f,-.18f-.11f*(i%2));
                Coconut(p,.177f+.012f*(i%3));
            }
        }

        // Stilt-root mangrove and a taller forest tree. Point-sampled
        // branch cards occupy different planes around each branch tip.
        // Two anchored ends share the parent branches' sway heights. A slack
        // catenary-like arc crosses the opening below the crown.
        void Liana(P a,P b,float sag)
        {
            P last=a;
            const float heading=std::atan2(b.z-a.z,b.x-a.x);
            for(int j=1;j<=10;++j)
            {
                float t=j*.1f;
                P next=a*(1-t)+b*t;
                next.y-=4*sag*t*(1-t);
                Segment(last,next,.037f,.036f,3,Stem,.78f);
                if(j%2==0 && j<10)
                {
                    Blade(next,heading+(j%4?1.4f:-1.3f),.41f,.03f,.17f,.28f,Leaf,1.24f);
                }
                last=next;
            }
        }

        void Canopy(bool mangrove,bool distant=false,bool lianas=false)
        {
            const float h=(mangrove?3.1f:9.f)*(1-.14f*Habit());
            const float size=(mangrove?1.72f:3.25f)*(1+.19f*Habit());
            P fork={mangrove?.26f:.57f,h*.65f,mangrove?0.f:-.37f};
            if(mangrove && !distant)
                for(int i=0;i<6;i++)
                {
                    float a=i*Tau/6+.24f*std::sin(i*4.f);
                    P elbow=Radial(a,.82f+.24f*std::sin(i*2.f),.8f+.28f*std::cos(i*3.f));
                    Segment(Radial(a+.26f,1.57f+.45f*std::cos(i*4.f),-.58f),elbow,.055f,.095f,4,Wood,.62f);
                    Segment(elbow,fork,.095f,.135f,4,Wood,.7f);
                }
            if(mangrove || distant)
                Segment({0,mangrove?-.36f:-1.2f,0},fork,size*.11f,size*.064f,3,Wood,.82f);
            else
            {
                P knee={-.24f,1.26f,.18f};
                Segment({0,-1.2f,0},knee,.46f,.31f,6,Wood,.84f);
                P mid={-.05f,h*.389f,-.31f};
                Segment(knee,mid,.31f,.24f,6,Wood,.88f);
                Segment(mid,fork,.24f,.18f,5,Wood,.97f);
                // Flared buttresses break up the cylindrical trunks.
                for(int i=0;i<5;i++)
                {
                    float a=i*2.4f;
                    P foot=Radial(a,1.16f+.25f*std::sin(4.f*i),-.47f);
                    P side=Radial(a+Tau/4,.15f);
                    P top=knee+P{0,.74f+.53f*std::sin(i*3.f),0};
                    Quad(foot+side*(-1),foot+side,top+side,top+side*(-1),Wood,.72f,a);
                    Quad(foot+side,foot+Radial(a+Tau/2,1),knee,top+side,Wood,.86f,a+Tau/4);
                    Quad(foot+Radial(a+Tau/2,1),foot+side*(-1),top+side*(-1),knee,Wood,.78f,a-Tau/4);
                }
            }
            P previous{};
            for(int i=0;i<7+Habit();i++)
            {
                float a=2.4f*i, tier=i/(6.f+Habit());
                P end=fork+Radial(a,size*(1.11f-.96f*tier+.24f*std::sin(i*3.8f)),
                    h*(.24f+.38f*tier+.09f*std::cos(i*4.f)));
                if(!mangrove && !distant)
                {
                    P bend=fork*.44f+end*.56f+Radial(a+Tau/4,.42f,.17f*(i%3));
                    Segment(fork,bend,.24f,.14f,5,Wood,.89f);
                    Segment(bend,end,.14f,.062f,4,Wood,.87f);
                    if(lianas && (i==1 || i==3))
                        Liana(previous,end,(i==1 ? 3.15f : 1.84f)+.53f*Habit());
                    previous=end;
                    P twig=bend+Radial(a-1.34f,1.42f,.78f);
                    Segment(bend,twig,.101f,.034f,3,Wood,.84f);
                    Blade(twig,a-.84f,1.54f,.49f,.56f,1.25f,Bough,1.14f);
                    if(i==0 || i==2 || i==4)
                    {
                        Vine(twig,twig.y*(.66f+.072f*i),a,false);
                        Vine(twig+Radial(a,.24f),twig.y*(.52f+.052f*i),a+1.63f,false);
                    }
                }
                else Segment(fork,end,.069f*size,.027f*size,distant?3:4,Wood,.72f);
                // Keep the full crown silhouette even after the trunk, vines and twigs simplify.
                for(int j=0;j<5;j++)
                {
                    float phi=a+Tau*j/5;
                    P side=Radial(phi+Tau/4,size*.92f);
                    P base=end+Radial(phi,-size*.31f,-size*.27f);
                    P top=end+Radial(phi,size*.95f,size*(.5f+.55f*(j%2)));
                    Quad(base+side*(-1),base+side,top+side,top+side*(-1),Bough,
                        .91f+.46f*tier+.13f*(j%2),phi);
                    Bind(vertices.size()-6,end,top,.26f,.016f);
                }
            }
        }

        // The local +X axis points down the fall line. Long curtains of
        // foliage hang below the root at the lip of the cliff.
        void Thicket(bool distant)
        {
            for(int i=0;i<7;i++)
            {
                float a=i*2.4f;
                P center=Radial(a,1.73f+.43f*Habit(),1.1f-.27f*Habit()+.71f*std::sin(4.f*i))+P{.91f,0,0};
                if(!distant) Segment({0,-.75f,0},center,.17f,.06f,3,Wood,.63f);
                for(int j=0;j<(distant?2:4);j++)
                {
                    float phi=a+1.57f*j;
                    P side=Radial(phi+Tau/4,1.94f);
                    P base=center+Radial(phi,-.86f,-1.05f);
                    P top=center+Radial(phi,1.31f,1.63f-.51f*(j%2));
                    Quad(base+side*(-1),base+side,top+side,top+side*(-1),Bough,1.15f+.19f*(i%3),phi);
                    Bind(vertices.size()-6,center,top,.32f,.029f);
                }
            }
            for(int j=0;j<7;j++)
            {
                float a=(j-3)*.38f;
                P top=Radial(a,2.31f,1.39f);
                P tip=Radial(a,3.91f,-2.7f-.9f*Habit()-3.6f*std::abs(std::sin(j*4.f)));
                P side=Radial(a+Tau/4,1.14f);
                Quad(top+side*(-1),top+side,tip+side*.56f,tip+side*(-.56f),Bough,1.03f,a);
                RigStrip(vertices.size()-6,.28f,.013f);
                if(!distant)
                {
                    Quad(top+side*(-.43f),top+side*.43f,tip+side+P{.5f,-.84f,0},
                        tip+side*(-.24f)+P{.5f,-.84f,0},Fern,1.35f,a);
                    RigStrip(vertices.size()-6,.33f,.019f);
                }
            }
        }

        // Three asymmetric, bevelled silhouettes. The cap spans the
        // shoulder instead of bringing every face to a common peak.
        void Stones(int type)
        {
            const float height=type==0?.105f:type==1?.296f:.21f;
            const float length=type==0?.41f:.32f;
            P foot[8],rim[8],top[8];
            for(int j=0;j<8;j++)
            {
                float a=j*Tau/8+.08f*std::sin(j*3.f+type);
                float radius=1+.13f*std::sin(j*4.7f+type*5.f);
                P p={length*radius*std::cos(a),0,.245f*radius*std::sin(a)};
                foot[j]=p*.92f+P{0,-.145f,0};
                rim[j]=p+P{0,height*(.32f+.14f*std::sin(a*3)),0};
                top[j]=p*(.68f+.13f*std::cos(3*a+type))+P{-.033f,height*(.93f+.17f*std::sin(a)),.023f};
            }
            for(int j=0;j<8;j++)
            {
                int k=(j+1)%8;
                float a=(j+.5f)*Tau/8;
                Quad(foot[j],foot[k],rim[k],rim[j],Rock,.71f,a,0,.4f);
                Quad(rim[j],rim[k],top[k],top[j],Rock,1.04f,a,.4f,.95f);
            }
            for(int j=0;j<3;j++)
                Quad(top[j],top[j+1],top[6-j],top[7-j],Rock,1.34f,.4f,j/3.f,(j+1)/3.f);
            if(type==2)
            {
                // Overlapping pockets of tiny leaves on one shoulder
                // and in the damp soil beside the foot.
                for(int j=0;j<17;j++)
                {
                    float a=2.4f*j, r=.5f+.5f*std::sin(3.7f*j);
                    P root=j<7 ? P{-.12f,.175f,.07f}:P{.25f,-.025f,.12f};
                    root=root+Radial(a,.08f*r);
                    P end=root+Radial(a,.054f+.083f*r,.052f+.057f*(1-r));
                    P w=Radial(a+Tau/4,.037f,.012f);
                    Quad(root+w*(-.28f),root+w*.28f,end+w,end+w*(-1),Shield,1.25f+.67f*r,a);
                }
            }
        }

        void ShoreDebris(bool kelp)
        {
            if(kelp)
            {
                // Twisted strips of wrack, with a ragged, folded edge.
                for(int i=0;i<3;i++)
                {
                    float a=.57f*i-.25f;
                    auto edge=[&](int j,float sign) {
                        float phase=j*1.6f+i;
                        return Radial(a,j*(.086f-.011f*i),.018f+.014f*std::sin(phase))+
                            Radial(a+Tau/4,.048f*std::sin(phase*.76f)+sign*(j==5?.009f:.03f),
                                sign*.025f*std::cos(phase));
                    };
                    for(int j=0;j<5;j++)
                        Quad(edge(j,-1),edge(j,1),edge(j+1,1),edge(j+1,-1),Stem,.77f+.15f*i,a,j*.2f,(j+1)*.2f);
                }
            }
            else
            {
                // A broken fan shell with raised radial ribs and a chipped lip.
                auto fan=[](int j,float t) {
                    float a=(j-4)*.17f;
                    float radius=t*(j==2?.086f:.108f+.007f*std::cos(3.f*j));
                    return Radial(a,radius,.004f+.031f*std::sin(t*3.2f)+.005f*(j%2));
                };
                for(int j=0;j<8;j++)
                    for(int k=0;k<2;k++)
                        Quad(fan(j,k*.5f),fan(j+1,k*.5f),fan(j+1,(k+1)*.5f),fan(j,(k+1)*.5f),
                             Rock,j%2?2.67f:2.12f,.12f,k*.5f,(k+1)*.5f);
            }
        }

        void SmallFern()
        {
            for(int i=0;i<8;i++)
            {
                float a=2.4f*i+.41f*std::sin(6.8f*i);
                float t=.5f+.5f*std::sin(i*3.8f);
                Blade(Radial(a,.03f,-.034f),a,.42f-.26f*t+.079f*Habit(),.09f+.27f*t-.06f*Habit(),
                      .137f-.084f*t,.069f+.032f*t,i%3?Fern:WideFern,1.42f+.52f*t);
            }
        }

        // A spreading mat of runners and a tighter upright seedling.
        void Groundcover(bool upright)
        {
            for(int i=0;i<(upright?7:12)+2*Habit();i++)
            {
                float t=.5f+.5f*std::sin(i*4.f);
                float a=upright?i*2.4f+.52f*t:(i%2?1.25f:-1.45f)+.74f*std::sin(i*5.f);
                P root=upright?Radial(a,.066f*t,-.037f):P{.068f*i-.39f,-.032f,.12f*std::sin(i*.57f)};
                float reach=.11f+.16f*t+.05f*Habit();
                P mid=root+Radial(a,reach*.61f,upright?.23f+.18f*t:.091f+.097f*t);
                P tip=mid+Radial(a,reach,upright?.29f*t-.07f:-.058f);
                P side=Radial(a+Tau/4,.062f+.06f*t,.029f);
                Tile tile=upright?Leaf:Shield;
                Quad(root+side*(-.14f),root+side*.14f,mid+side,mid+side*(-1),tile,1.13f,a,0,.5f);
                Quad(mid+side*(-1),mid+side,tip+side*.45f,tip+side*(-.45f),tile,1.64f,a,.5f,1);
                RigStrip(vertices.size()-12,.92f,.053f);
            }
        }

        void Rosette(Tile blade,float height)
        {
            bool tree=height>0;
            height*=1-.16f*Habit();
            float size=tree?2.46f:blade==Fern?.84f:1.1f;
            if(tree) Segment({0,-.75f,0},{0,height,0},.245f,.18f,6,Wood,.64f);
            for(int i=0;i<11+2*Habit();i++)
            {
                float a=i*2.4f+.35f*std::sin(i*4.2f),t=i/(10.f+2*Habit());
                float reach=size*(1.03f-.67f*t+.14f*Habit())*(.86f+.22f*std::cos(i*3.8f));
                float rise=size*((tree?-.52f:.06f)+1.12f*t-.18f*Habit());
                P root={0,tree?height:-.10f,0};
                P mid=root+Radial(a,reach*.46f,.5f*rise+.43f*size);
                P tip=root+Radial(a,reach,rise);
                P side=Radial(a+Tau/4,size*(blade==Fern?.21f:.41f),.09f*size);
                float shade=1.06f+.75f*t;
                Quad(root+side*(-.1f),root+side*.1f,mid+side,mid+side*(-1),blade,shade,a,0,.5f);
                Quad(mid+side*(-1),mid+side,tip+side,tip+side*(-1),blade,shade,a,.5f,1);
                RigStrip(vertices.size()-12,tree?.49f:.88f,.051f);
            }
        }

        void Tuft(bool dry)
        {
            // Narrow overlapping blades keep their roots coherent up close.
            for(int j=0;j<21+5*Habit();j++)
            {
                float a=2.4f*j+.37f*std::sin(j*4.f), extent=.15f+.82f*std::abs(std::sin(4.2f*j));
                P side=Radial(a+Tau/4,.052f);
                P base={.18f*std::sin(j*3.7f),-.12f,.081f*std::cos(j*1.9f)};
                P tip=Radial(a,(.64f+.14f*Habit())*extent,.86f-.12f*Habit()-.47f*extent+.11f*std::sin(j*7.f));
                P mid=base*.55f+tip*.45f+P{0,.13f,0};
                auto tile=dry?DryGrass:Grass;
                Quad(base+side*(-1),base+side,mid+side*.74f,mid+side*(-.74f),tile,.86f,a,0,.5f);
                Quad(mid+side*(-.74f),mid+side*.74f,tip,tip,tile,1.25f,a,.5f,1);
                RigStrip(vertices.size()-12,1.08f,.1f);
            }
        }

        // Debris-free spray. Each diamond gets its own launch phase and
        // velocity in FloraVS. The shader faces it towards the camera.
        void Spray()
        {
            for(int i=0;i<14;i++)
            {
                auto drop=[&](float x,float y) {
                    return Vertex{{x,y,0},{-1,0},{float(model),1,i*2.4f},{0,0}};
                };
                auto a=drop(-1,0),b=drop(0,-1),c=drop(1,0),d=drop(0,1);
                vertices.insert(vertices.end(),{a,b,c,a,c,d});
            }
        }

        // A broad curving blade, rolled around its midrib and tapered
        // at the stem. All strips keep a shared UV along the length.
        void Blade(P root,float a,float length,float lift,float arc,float width,Tile tile,float light,
                   float flexibility=1)
        {
            auto center=[&](float t) {
                return root+Radial(a,length*t,lift*t+4*arc*t*(1-t))+
                    Radial(a+Tau/4,.13f*length*std::sin(t*2.9f));
            };
            auto side=[&](float t) {
                return Radial(a+Tau/4,width*(.45f+.55f*std::sin(t*2.6f)),width*.43f*std::sin(a+t*3));
            };
            for(int j=0;j<3;j++)
            {
                float u=j/3.f,v=(j+1)/3.f;
                Quad(center(u)+side(u)*(-1),center(u)+side(u),center(v)+side(v),center(v)+side(v)*(-1),
                    tile,light*(j==0?.74f:j==1?1:1.12f),a,u,v);
            }
            RigStrip(vertices.size()-18,flexibility*(tile==Bough?.38f:tile==SplitLeaf?.62f:.93f),
                flexibility*(tile==Bough?.036f:tile==SplitLeaf?.048f:.058f));
        }

        // Long petioles carry a heart-shaped, perforated blade. Bind each
        // petiole and its blade as one shoot, with a fold across the leaf.
        void Monstera()
        {
            const int leaves=8+Habit();
            for(int i=0;i<leaves;i++)
            {
                const float a=i*2.39996f+.22f*std::sin(i*3.6f+form);
                float t=float(i)/(leaves-1);
                float reach=(.84f-.61f*t)*(1+.21f*Habit());
                P foot=Radial(a,.083f,-.13f);
                P elbow=Radial(a,.32f*reach,.29f+.34f*t);
                P node=Radial(a,reach,.58f+.81f*t-.18f*Habit()+.13f*std::cos(4.f*i));
                size_t start=vertices.size();
                Segment(foot,elbow,.037f,.026f,4,Stem,.77f);
                float size=.99f+.17f*std::sin(4.f*i+.6f*form)+.08f*Habit();
                float rise=-.39f+.96f*t;
                P blade=Radial(a,size*(.95f-.14f*t),size*rise);
                P tip=node+blade;
                P mid=node+blade*.45f+P{0,.22f*size,0};
                // The first few rows of the cutout have a notch at the base.
                Segment(elbow,node*.71f+mid*.29f,.026f,.016f,4,Stem,1.14f);
                P wing=Radial(a+Tau/4,size*.49f,size*.127f*std::sin(a*4));
                float shade=1.22f+.65f*t;
                Quad(node+wing*(-.90f),node+wing*.90f,mid+wing,mid+wing*(-1),
                     SwissCheese,shade,a,0,.45f);
                size_t fold=vertices.size();
                Quad(mid+wing*(-1),mid+wing,tip+wing*.87f,tip+wing*(-.87f),
                     SwissCheese,shade*1.16f,a,.45f,1);
                Bind(start,foot,tip,.65f,.036f,fold);
            }
            // Short shoots fill the gaps below the mature leaves.
            for(int i=0;i<4;++i)
            {
                float a=i*2.4f+1.38f+.45f*form;
                P root=Radial(a,.09f,-.07f),mid=Radial(a,.44f,.42f+.13f*std::cos(a));
                P tip=Radial(a,.88f+.16f*Habit(),.18f+.12f*i);
                P wing=Radial(a+Tau/4,.28f,.075f*std::sin(a));
                Quad(root+wing*(-.24f),root+wing*.24f,mid+wing,mid+wing*(-1),SwissCheese,1.27f,a,0,.46f);
                Quad(mid+wing*(-1),mid+wing,tip+wing*.78f,tip+wing*(-.78f),SwissCheese,1.49f,a,.46f,1);
                RigStrip(vertices.size()-12,.78f,.045f);
            }
        }

        void JungleFern(bool fan)
        {
            for(int i=0;i<12+2*Habit();++i)
            {
                float a=i*2.4f,t=i/(11.f+2*Habit());
                float len=(fan?1.44f:2.07f)*(1+.15f*Habit()-.54f*t);
                float height=(fan?.21f:.05f)+t*(fan?1.94f:1.21f);
                Blade({0,-.12f,0},a,len,height,.38f+.26f*std::cos(a),
                    fan?.75f:.39f,fan?Fan:(i%2?WideFern:Fern),1.56f+.83f*t);
            }
        }

        void Vine(P top,float length,float angle,bool trailing)
        {
            P last=top;
            for(int j=1;j<=8;j++)
            {
                float t=j/8.f;
                P next=top+Radial(angle+(trailing?.65f:.74f)*std::sin(6*t),trailing?t*length:.76f*t,
                    trailing?.07f*std::sin(9*t):-length*t);
                P side=Radial(angle+Tau/4,trailing?.041f:.029f);
                Quad(last+side*(-1),last+side,next+side,next+side*(-1),Stem,.84f,angle);
                if(!trailing) Quad(last+P{.035f,0,0},last+P{-.035f,0,0},next+P{-.035f,0,0},next+P{.035f,0,0},Stem,.84f,angle);
                float phi=angle+(j%2?1.26f:-1.26f);
                P tip=next+Radial(phi,trailing?.36f:.52f,trailing?.18f:-.51f);
                P s=Radial(phi+Tau/4,trailing?.19f:.24f,.045f);
                Quad(next+s*(-.38f),next+s*.38f,tip+s,tip+s*(-1),Leaf,1.5f+.32f*(j%2),phi);
                RigStrip(vertices.size()-6,.76f,.063f);
                last=next;
            }
        }

        void Creeper()
        {
            for(int i=0;i<3+Habit();i++) Vine({0,.054f,0},1.15f+.33f*i,2.4f*i,true);
        }

        void Banana()
        {
            P base={0,-.29f,0},elbow={.08f,1.23f,.04f},crown={.38f+.36f*Habit(),2.67f-.32f*Habit(),.19f};
            Segment(base,elbow,.26f,.19f,5,Stem,.91f);
            Segment(elbow,crown,.19f,.13f,5,Stem,1.23f);
            for(int i=0;i<10+2*Habit();i++)
            {
                float t=i/(9.f+2*Habit());
                Blade(crown,i*2.4f,2.65f-1.74f*t*t,-1.45f+t*4.4f-.52f*Habit(),.92f-.46f*t,.54f,SplitLeaf,1.23f+t*.74f);
            }
            P stem=crown+P{.62f,-.29f,0};
            Segment(crown,stem,.069f,.044f,4,Stem,1.23f);
            Segment(stem,stem+P{0,-.93f,0},.044f,.022f,4,Stem,1.16f);
            // Each hand curves upward. Sweep rings perpendicular to
            // the arc so the fruit retains volume even at the elbow.
            for(int i=0;i<15;i++)
            {
                float a=i*2.4f;
                P start=stem+Radial(a,.03f,-.23f-.19f*(i%3));
                auto ring=[&](int j,int k) {
                    float t=j*.25f,phi=k*Tau/5;
                    P center=start+Radial(a,.28f*std::sin(1.48f*t),.28f*(1-std::cos(1.48f*t))-.046f*t);
                    float radius=(.024f+.029f*std::sin(t*3.14f))*(j==4?.55f:1);
                    float u=radius*std::cos(phi);
                    return center+Radial(a,-u*std::sin(t*1.48f),u*std::cos(t*1.48f))+
                        Radial(a+Tau/4,radius*std::sin(phi));
                };
                for(int j=0;j<4;j++) for(int k=0;k<5;k++)
                    Quad(ring(j,k),ring(j,k+1),ring(j+1,k+1),ring(j+1,k),Peel,
                        1.14f+.32f*std::cos(k*Tau/5),a,j*.25f,(j+1)*.25f);
            }
        }

        void Pineapple()
        {
            for(int i=0;i<15;i++)
            {
                float t=i/14.f;
                Blade({0,-.09f,0},i*2.4f,.87f-.49f*t+.16f*Habit(),.16f+.65f*t-.09f*Habit(),
                    .21f,.105f,Shield,1.24f+.38f*t,.69f-.31f*t);
            }
            Segment({0,0,0},{0,.71f,0},.064f,.045f,4,Stem,1);
            // Wrap the rind over the plump centre and narrow shoulders.
            for(int i=0;i<6;i++)
            {
                float u=i/6.f,v=(i+1)/6.f;
                float r=.109f+.056f*std::sin(u*Tau/2);
                float s=.109f+.056f*std::sin(v*Tau/2);
                for(int k=0;k<8;k++)
                {
                    float a=k*Tau/8,b=a+Tau/8;
                    Quad(Radial(a,r,.63f+.41f*u),Radial(b,r,.63f+.41f*u),
                        Radial(b,s,.63f+.41f*v),Radial(a,s,.63f+.41f*v),Rind,1.32f,a,u,v);
                }
            }
            for(int i=0;i<9;i++)
                Blade({0,1,0},i*2.4f,.22f-i*.018f,.13f+i*.047f,.062f,.069f,Leaf,1.47f,.14f);
        }

        void Mango()
        {
            P fork={.24f+.22f*Habit(),1.52f-.4f*Habit(),-.23f};
            Segment({0,-.45f,0},fork,.23f,.14f,5,Wood,.92f);
            for(int i=0;i<6;i++)
            {
                float a=i*2.4f;
                P end=fork+Radial(a,1.7f+.4f*Habit()-i*.19f,1.28f+.38f*i);
                Segment(fork,end,.13f,.05f,3,Wood,.85f);
                for(int j=0;j<5;j++)
                    Blade(end,a+j*1.256f,1.49f,.25f+.81f*(j%2),.64f,1.31f,Bough,1.03f+.057f*i);
                for(int k=0;k<3;k++)
                {
                    P tip=end+Radial(a+k,.39f,-.48f-k*.19f);
                    Segment(end,tip,.018f,.01f,3,Stem,.86f);
                    P mid=tip+P{.026f,-.13f,0};
                    P shoulder=tip+P{.016f,-.054f,0};
                    P low=mid+P{-.014f,-.089f,0};
                    Segment(tip,shoulder,.023f,.085f,6,MangoSkin,1.2f,1,.8f);
                    Segment(shoulder,mid,.085f,.106f,6,MangoSkin,1.09f,.8f,.52f);
                    Segment(mid,low,.106f,.089f,6,MangoSkin,.95f,.52f,.21f);
                    Segment(low,mid+P{-.063f,-.15f,0},.089f,.014f,6,MangoSkin,.79f,.21f,0);
                }
            }
        }

        void Flowers(bool torch)
        {
            for(int i=0;i<8;i++)
                Blade({0,-.07f,0},i*2.4f,.82f-i*.048f,.08f+i*.085f,.23f,.21f,Leaf,1.47f);
            for(int k=0;k<3+Habit();k++)
            {
                float a=k*2.4f;
                P top=Radial(a,.4f+.14f*Habit(),(torch?1.4f:.92f)-.15f*Habit()-.19f*k);
                size_t stalk=vertices.size();
                Segment({0,-.05f,0},top,.024f,.012f,3,Stem,1.23f);
                for(int j=0;j<(torch?9:6);j++)
                {
                    float phi=2.4f*j;
                    P root=top+P{0,torch?j*.057f:0,0};
                    float reach=torch?.24f-.014f*j:.32f;
                    P tip=root+Radial(phi,reach,torch?.19f:.1f+.15f*std::sin(phi));
                    P s=Radial(phi+Tau/4,torch?.115f:.154f,.035f);
                    Quad(root+s*(-.29f),root+s*.29f,tip+s,tip+s*(-1),torch?Hibiscus:Petal,1.43f,phi);
                }
                P side=Radial(a+Tau/4,.14f);
                P up=Radial(a,-.074f,.13f);
                P middle=top+P{0,torch?.48f:.067f,0};
                Quad(middle+side*(-1)+up*(-1),middle+side+up*(-1),middle+side+up,middle+side*(-1)+up,Gold,1.34f,a);
                Bind(stalk,{0,-.05f,0},middle,.67f,.033f);
            }
        }

        // P02 orange hibiscus. Broad, folded leaves surround the blooms
        // facing different directions, each with a projecting stamen.
        void Shrub(bool flowering=false)
        {
            for(int i=0;i<(flowering?10:6)+2*Habit();++i)
            {
                float angle=2.39996f*i;
                P root={0,-.32f,0}, top=Radial(angle,.34f+.17f*Habit(),.89f-.14f*Habit()+.23f*std::sin(i*4.f));
                Segment(root,top,.037f,.017f,3,Stem,1);
                for(int j=0;j<4;++j)
                {
                    float t=.48f+.16f*j, a=angle+(j%2?1.14f:-1.14f);
                    P base=root*(1-t)+top*t, mid=base+Radial(a,.26f,.26f);
                    P tip=base+Radial(a,.57f,-.13f+j*.11f), side=Radial(a+Tau/4,.24f,.05f);
                    Quad(base+side*(-.32f),base+side*.32f,mid+side,mid+side*(-1),Leaf,1.04f+.13f*j,a,0,.5f);
                    Quad(mid+side*(-1),mid+side,tip+side,tip+side*(-1),Leaf,1.04f+.13f*j,a,.5f,1);
                    RigStrip(vertices.size()-12,.81f,.058f);
                }
                if(i>=(flowering?8:3)+2*Habit()) continue;
                P across=Radial(angle+Tau/4,.245f), up=Radial(angle,-.145f,.20f);
                P center=top+up*.86f;
                Quad(center+across*(-1)+up*(-1),center+across+up*(-1),center+across+up,
                     center+across*(-1)+up,form==2?Petal:Hibiscus,1.14f,angle);
                P point=center+Radial(angle,.13f,.125f);
                Segment(center,point,.014f,.011f,3,Pollen,1.18f);
                Segment(point,point+P{0,.052f,0},.029f,.022f,4,Pollen,1.35f);
            }
        }
    };
}
