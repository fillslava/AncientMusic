#include "render/Architecture.h"

#include <algorithm>
#include <cmath>

namespace temple {
namespace {
using V = glm::vec3;
constexpr float pi = 3.14159265f;
enum Material {
    Sky, Grass, Pavement, Soapstone, Frieze, Bronze, Lotus, Lattice,
    Limestone, Step, Dark, Sarsen, Bluestone, Rug, Plaster, Red, Glass, Dome, Lamp, Foliage, Roof, Schist
};

V radial(float a) { return {std::cos(a),0,std::sin(a)}; }
V up(float y) { return {0,y,0}; }

struct Builder : Architecture {
    void quad(V a, V b, V c, V d, Material m) {
        V normal = glm::normalize(glm::cross(b-a,c-a));
        for (auto v : {a,b,c,a,c,d}) vertices.push_back({v,normal,float(m)});
    }

    // Centre at the bottom, full dimensions. A ratio below one tapers the top.
    void box(V p, V size, Material m, float angle=0, float ratio=1) {
        V u = radial(angle)*(.5f*size.x), v = radial(angle+pi/2)*(.5f*size.z);
        V h = p+up(size.y);
        V edge[] = {-u-v,u-v,u+v,-u+v};
        for (int i=0; i<4; ++i) {
            V a=edge[i], b=edge[(i+1)%4];
            quad(p+a,p+b,h+b*ratio,h+a*ratio,m);
        }
        quad(h+edge[0]*ratio,h+edge[1]*ratio,h+edge[2]*ratio,h+edge[3]*ratio,m);
        quad(p+edge[0],p+edge[1],p+edge[2],p+edge[3],m);
    }

    void ring(V p, float r, float width, float height, Material m, int n=64) {
        for (int i=0; i<n; ++i) {
            V a=radial(2*pi*i/n), b=radial(2*pi*(i+1)/n);
            V q=p+up(height);
            quad(p+a*r,p+b*r,q+b*r,q+a*r,m);
            quad(p+a*(r-width),p+b*(r-width),q+b*(r-width),q+a*(r-width),m);
            quad(p+a*r,p+b*r,p+b*(r-width),p+a*(r-width),m);
            quad(q+a*r,q+b*r,q+b*(r-width),q+a*(r-width),m);
        }
    }

    void canopy(V p, float r, float h, Material m, int half=0) {
        auto point = [&](int i, int j) {
            float a = half ? pi*(i/64.f-.5f)+(half<0 ? pi : 0) : 2*pi*i/64;
            float b = pi*j/48;
            return p+radial(a)*(r*std::cos(b))+up(h*std::sin(b));
        };
        for (int i=0; i<64; ++i)
            for (int j=0; j<24; ++j)
                quad(point(i,j),point(i+1,j),point(i+1,j+1),point(i,j+1),m);
    }

    void cutaway() { cutawayCount = static_cast<int>(vertices.size()); }

    void oval(V p, V extent, Material m, float tilt=0) {
        auto vertex=[&](int i, int j) {
            float a=pi*i/12,b=pi*(j/16.f-.5f);
            V q=extent*(radial(a)*std::cos(b)+up(std::sin(b)));
            float c=std::cos(tilt),s=std::sin(tilt);
            return p+V{q.x*c-q.y*s,q.x*s+q.y*c,q.z};
        };
        for (int i=0;i<24;++i)
            for (int j=0;j<16;++j)
                quad(vertex(i,j),vertex(i+1,j),vertex(i+1,j+1),vertex(i,j+1),m);
    }

    // Recumbent Nandi facing the shrine, with a folded foreleg on either side.
    void nandi(V p) {
        box(p,{4.7f,.22f,2.24f},Frieze);
        box(p+up(.22f),{4.52f,.18f,2.14f},Schist);
        oval(p+V{.31f,1.18f,0},{1.59f,.82f,.83f},Schist);
        oval(p+V{-.26f,1.8f,0},{.53f,.52f,.65f},Schist);
        oval(p+V{-.81f,1.54f,0},{.56f,.92f,.62f},Schist,.4f);
        oval(p+V{-1.32f,2.03f,0},{.62f,.5f,.54f},Schist,-.14f);
        oval(p+V{-1.78f,1.78f,0},{.36f,.25f,.42f},Schist);
        oval(p+V{-1.81f,1.67f,0},{.31f,.09f,.38f},Frieze);
        for (float s : {-1.f,1.f}) {
            oval(p+V{1.22f,1,.48f*s},{.69f,.59f,.43f},Schist,.4f);
            oval(p+V{.85f,.62f,.67f*s},{.89f,.24f,.27f},Schist);
            oval(p+V{-1.15f,.67f,.55f*s},{.79f,.25f,.24f},Schist,-.12f);
            oval(p+V{-1.08f,2.13f,.64f*s},{.2f,.15f,.39f},Schist);
            oval(p+V{-1.21f,2.51f,.35f*s},{.16f,.4f,.13f},Frieze,-.21f);
            oval(p+V{-1.21f,2.77f,.35f*s},{.09f,.16f,.091f},Bronze);
            oval(p+V{-1.67f,2.11f,.41f*s},{.127f,.104f,.072f},Frieze);
            oval(p+V{-1.73f,2.115f,.423f*s},{.078f,.065f,.052f},Dark);
            oval(p+V{-2.096f,1.82f,.164f*s},{.047f,.05f,.062f},Dark);
            for (int j=0;j<12;++j) {
                float a=j*.176f;
                oval(p+V{-.84f-.24f*std::cos(a),1.87f-.83f*std::cos(a),s*.65f*std::sin(a)},
                     {.096f,.096f,.096f},Bronze);
            }
        }
        oval(p+V{-1.14f,.95f,0},{.13f,.19f,.13f},Bronze);
    }

    void hoysala(const RoomGeometry& room) {
        box({-8,-.25f,0},{24,.25f,37},Pavement);
        for (float z : {-9.f,9.f}) {
            nandi({14,0,z});
            box({14,-.25f,z},{14,.25f,14},Pavement);
            box({5.5f,-.2f,z},{3,.2f,4.2f},Pavement);
            // Recessed west shrine and layered door surround.
            for (int i=0; i<6; ++i) {
                for (float side : {-1.f,1.f})
                    box({-19.8f+.17f*i,0,z+side*(2.45f-.19f*i)},
                        {.32f,4.55f-.25f*i,.32f},i%2 ? Frieze : Soapstone);
                box({-19.8f+.17f*i,4.45f-.25f*i,z},{.4f,.22f,5.3f-.38f*i},Frieze);
            }
            box({-19.86f,0,z},{.18f,4.45f,5.7f},Dark);
            for (float side : {-1.f,1.f}) {
                box({-19.79f,0,z+side*5.9f},{.3f,4.9f,6.2f},Lattice);
                box({3.66f,0,z+side*5.7f},{.38f,.76f,6.6f},Frieze);
                box({3.66f,.76f,z+side*5.7f},{.18f,3.8f,6.6f},Lattice);
            }
            box({-8,0,z*2},{23.5f,.78f,.6f},Frieze);
            box({-8,.78f,z*2},{23.5f,3.9f,.22f},Lattice);
        }
        cutaway();
        for (float z : {-9.f,9.f}) {
            // Four ceiling slabs leave the central square open to the lotus canopy.
            const float r = room.domeRadiusM;
            for (float sign : {-1.f,1.f}) {
                box({-8+sign*(12+r)*.5f,4.9f,z},{12-r,.45f,18},Soapstone);
                box({-8,4.9f,z+sign*(9+r)*.5f},{2*r,.45f,9-r},Soapstone);
                for (float dx : {3.f,7.f,11.f})
                    box({-8+sign*dx,4.53f,z},{.58f,.39f,18},Frieze);
                for (float dz : {3.f,6.f})
                    box({-8,4.57f,z+sign*dz},{24,.34f,.48f},Frieze);
                for (float dx : {3.f,6.f}) {
                    box({14+dx*sign,4.5f,z},{.46f,.42f,14},Frieze);
                    box({14,4.51f,z+dx*sign},{14,.4f,.46f},Frieze);
                }
            }
            V center{-8,4.9f,z};
            canopy(center,r,room.domeDepthM,Lotus);
            // Corner spandrels between the round canopy and square bay.
            for (int i=0; i<64; ++i) {
                V a=radial(pi*i/32), b=radial(pi*(i+1)/32);
                auto corner = [r](V v){ return v*((r+.05f)/std::max(std::abs(v.x),std::abs(v.z))); };
                quad(center+a*r,center+b*r,center+corner(b),center+corner(a),Frieze);
            }
            for (int i=0; i<7; ++i) {
                float t=.23f*i;
                ring(center+up(1.8f*std::sin(t)-.12f),r*std::cos(t)+.09f,.19f,.17f,i%2 ? Bronze : Frieze);
            }
            box({14,4.9f,z},{14.6f,.46f,14.6f},Soapstone);
            box({14,5.36f,z},{14.2f,1.3f,14.2f},Frieze,0,.7f);
        }
    }

    void pyramid() {
        constexpr float stairBase = 7.05f+kStairRun;
        const V origin{kStairFoot+stairBase,0,0};
        box({0,-.08f,0},{34,.08f,31},Pavement);
        constexpr float terrace=kStairRise/9, run=2.55f;
        for (int i=0; i<9; ++i) {
            float w=55.3f-2*run*i;
            V p=origin+up(i*terrace);
            box(p,{w,terrace-.32f,w},Limestone,0,(w-1.6f)/w);
            box(p+up(terrace-.32f),{w-1,.32f,w-1},Step);
            for (int k=0;k<4;++k) {
                float a=k*pi/2;
                V dir=radial(a), side=radial(a+pi/2);
                for (float sign : {-1.f,1.f}) {
                    int count = std::max(1,int((.5f*w-6)/2.5f));
                    for (int j=0; j<count; ++j) {
                        float span = (.5f*w-6)/count;
                        V base = p+dir*(.5f*w-.09f)+sign*side*(5.2f+(j+.5f)*span)+up(.29f);
                        V u=side*(span*.44f), v=up(1.76f)-dir*.6f;
                        quad(base-u,base+u,base+u+v,base-u+v,Step);
                    }
                }
            }
        }
        for (int k=0; k<4; ++k) {
            float a=k*pi/2;
            V dir=radial(a), side=radial(a+pi/2);
            constexpr float tread=kStairRun/kStairCount, rise=kStairRise/kStairCount;
            for (int j=0; j<kStairCount; ++j) {
                V p=origin+dir*(stairBase-(j+.5f)*tread);
                box(p,{tread,rise*(j+1),7.6f},Step,a);
            }
            for (float sign : {-1.f,1.f}) {
                V p=origin+dir*stairBase+side*(sign*4.28f);
                V ascent=up(kStairRise)-dir*kStairRun, u=side*.51f;
                quad(p-u+up(.66f),p+u+up(.66f),p+u+ascent+up(.66f),p-u+ascent+up(.66f),Limestone);
                for (float edge : {-1.f,1.f}) {
                    V b=p+u*edge;
                    quad(b,b+up(.66f),b+ascent+up(.66f),b+ascent-up(3),Limestone);
                    quad(b,b+ascent-up(3),b+ascent-up(4),b-up(.1f),Limestone);
                }
                if (k==2) {
                    box(p+dir*.54f,{2.25f,.42f,1.36f},Limestone,a);
                    box(p+up(.42f)+dir*.52f,{1.9f,.28f,1.21f},Dark,a);
                    box(p+up(.7f)+dir*.5f,{1.93f,.58f,1.38f},Limestone,a,.76f);
                    box(p+up(1.27f),{1.4f,.39f,1.35f},Step,a,.82f);
                }
            }
            box(origin+dir*5.94f+up(24),{.5f,4.4f,11.9f},Limestone,a);
            box(origin+dir*6.21f+up(24),{.08f,3.7f,k==2?6.6f:2.6f},Dark,a);
            if (k==2) for (float s : {-1.f,1.f})
                box(origin+dir*6.34f+side*s*1.12f+up(24),{.68f,3.9f,.68f},Limestone,a);
        }
        box(origin+up(28.35f),{12.95f,.48f,12.95f},Step);
        box(origin+up(28.83f),{12.52f,.89f,12.52f},Limestone);
        box(origin+up(29.72f),{13,.32f,13},Step);
        cutaway();
    }

    void stoneCircle(const TempleModel& temple) {
        const auto& posts = temple.pillars();
        for (const auto& stone : temple.bluestones()) {
            float a=stone.angle, h=stone.height;
            V p{stone.position.x,0,stone.position.z};
            box(p,{.59f,h,.83f},Bluestone,a+.08f*std::sin(a*15),.62f);
            box(p+up(h),{.37f,.18f,.52f},Bluestone,a,.55f);
        }
        box({-2.85f,0,0},{1.04f,.32f,4.35f},Bluestone,.13f,.91f);
        cutaway();
        for (int i=0; i<30; ++i) {
            float a=pi*i/15;
            V p=radial(a)*14.93f+up(posts[i].heightM-.035f);
            box(p,{1.06f,.81f,3.15f},Sarsen,a,.98f);
            box(p+up(.8f),{1.02f,.11f,3.06f},Sarsen,a,.88f);
        }
        for (int i=30;i<40;i+=2) {
            auto a=posts[i].position,b=posts[i+1].position;
            V p{.5f*(a.x+b.x),posts[i].heightM,.5f*(a.z+b.z)};
            float angle=std::atan2(p.z,p.x);
            box(p,{1.47f,.92f,4.93f},Sarsen,angle,.96f);
            box(p+up(.91f),{1.42f,.18f,4.68f},Sarsen,angle,.82f);
        }
    }

    // An arch spans the local Z axis, with alternate voussoirs and an infill above.
    void arch(V p, float angle, float r, float height, float thickness, bool window=false) {
        V dir=radial(angle), side=radial(angle+pi/2);
        V depth=dir*(thickness*.5f);
        auto point = [&](int i, float t) {
            float a = pi*i/32;
            return p+side*((r+t)*std::cos(a))+up((height+t)*std::sin(a));
        };
        for (int i=0; i<32; ++i) {
            float w = r*.105f;
            V a=point(i,0),b=point(i+1,0),c=point(i+1,w),d=point(i,w);
            Material m=i%2==0 ? Red : Plaster;
            quad(a-depth,b-depth,b+depth,a+depth,m);
            for (float sign : {-1.f,1.f}) {
                V q=depth*sign;
                quad(a+q,b+q,c+q,d+q,m);
                if (!window) {
                    V h=up(height+1.6f*w);
                    quad(d+q,c+q,c+q+h-up(c.y-p.y),d+q+h-up(d.y-p.y),Plaster);
                }
            }
            if (window) quad(a,b,b-up(b.y-p.y+.05f),a-up(a.y-p.y+.05f),Glass);
        }
    }

    void mosque(const RoomGeometry& room) {
        const float r=room.domeRadiusM;
        box({0,-.2f,0},{60,.2f,59},Rug);
        cutaway();
        for (int k=0; k<4; ++k) {
            float a=pi*k/2;
            V dir=radial(a), side=radial(a+pi/2);
            V wall=dir*(k%2 ? 29.f : 29.5f);
            box(wall,{.48f,22.f,59.6f},Plaster,a);
            for (float y : {1.f,8.5f,15.f}) {
                for (int i=-6; i<=6; ++i) {
                    V p=wall+side*(4.4f*i)-dir*.35f+up(y);
                    box(p,{.14f,3.8f,2.1f},Glass,a);
                    arch(p+up(3.8f),a,1.05f,1.5f,.2f,true);
                    for (float s : {-1.f,1.f})
                        box(p+side*1.12f*s,{.29f,3.8f,.14f},Red,a);
                    box(p-up(.23f),{.54f,.23f,2.56f},Plaster,a);
                }
            }
            for (float y : {.12f,7.f,13.95f,21.4f}) {
                box(wall-dir*.22f+up(y),{.69f,.5f,59.4f},Plaster,a);
                box(wall-dir*.42f+up(y+.11f),{.38f,.17f,59.4f},Bronze,a);
            }
            arch(dir*r+up(22),a,r-1.6f,12.4f,3.2f);
            if (k%2==0) {
                canopy(dir*r+up(22),r,12.4f,Dome,k==0 ? 1 : -1);
            } else {
                // High window gallery behind the great lateral arches.
                box(dir*15.f+up(21.9f),{.48f,14.4f,28.8f},Plaster,a);
                for (int i=-5; i<=5; ++i) {
                    V p=dir*14.64f+side*(i*2.15f)+up(23);
                    float h=8.f-.21f*i*i;
                    box(p,{.11f,h,1.34f},Glass,a);
                    arch(p+up(h),a,.67f,1.2f,.15f,true);
                }
            }
        }
        // Pendentives carry the square bay into the circular drum.
        for (int i=0;i<96;++i) {
            V a=radial(2*pi*i/96), b=radial(2*pi*(i+1)/96);
            auto corner=[r](V v){ return v*((r+1.68f)/std::max(std::abs(v.x),std::abs(v.z))); };
            quad(a*r+up(36.5f),b*r+up(36.5f),corner(b)+up(35.9f),corner(a)+up(35.9f),Plaster);
        }
        ring(up(36.3f),r+.38f,.44f,3.8f,Plaster,96);
        for (float y : {36.3f,39.82f}) ring(up(y),r+.55f,.96f,.32f,Bronze,96);
        for (int i=0; i<32; ++i) {
            float a=2*pi*i/32;
            V p=radial(a)*(r-.18f)+up(36.82f);
            box(p,{.13f,2.05f,1.16f},Glass,a);
            arch(p+up(2.05f),a,.58f,.72f,.15f,true);
        }
        canopy(up(40),r,room.domeDepthM,Dome);
        for (float sign : {-1.f,1.f}) {
            for (int i=0;i<5;++i) {
                float x=(i-2)*10.8f;
                arch({x,12,sign*19},pi/2,4.96f,5.25f,1.15f);
                V p{x,21.8f,sign*22.05f};
                canopy(p,5.4f,5.3f,Dome);
                ring(p-up(.42f),5.45f,.46f,.49f,Bronze);
            }
        }
        // Roof infill around the small domes. The panel shader cuts their round openings.
        box({0,21.78f,0},{59,.06f,58},Roof);
        for (float radius : {3.8f,7.4f}) {
            float y=4.8f+radius*.24f;
            ring(up(y),radius,.14f,.15f,Bronze);
            int lamps=radius>4 ? 48 : 24;
            for (int i=0;i<lamps;++i) {
                V p=radial(pi*2*i/lamps)*(radius-.08f)+up(y);
                if (i%6==0) box(p,{.027f,39.f,.027f},Bronze);
                box(p-up(.21f),{.18f,.24f,.18f},Lamp,0,.7f);
                box(p-up(.27f),{.13f,.06f,.13f},Bronze);
            }
        }
    }
};
} // namespace

Architecture buildArchitecture(const TempleModel& temple) {
    Builder b;
    if (temple.presetId()==TemplePresetId::Belur42) return {};
    b.box({0,-25,0},{380,215,380},Sky);
    b.box({0,-1,0},{350,.97f,350},Grass);
    if (temple.presetId()!=TemplePresetId::Suleymaniye) {
        const bool plain=temple.presetId()==TemplePresetId::Stonehenge;
        for (int i=0; i<260; ++i) {
            float a=2*pi*i/260;
            float radius=110.f+8.f*std::sin(i*13.4f);
            float height=(plain ? 3.f : 8.f)+2.f*std::sin(i*1.71f)+1.4f*std::sin(i*.18f);
            b.box(radial(a)*radius-up(1),{12,height+1.1f,12},Foliage,a,.38f);
        }
    }
    switch (temple.presetId()) {
        case TemplePresetId::Halebidu125: b.hoysala(temple.room()); break;
        case TemplePresetId::ElCastillo: b.pyramid(); break;
        case TemplePresetId::Stonehenge: b.stoneCircle(temple); break;
        case TemplePresetId::Suleymaniye: b.mosque(temple.room()); break;
        default: break;
    }
    return b;
}

} // namespace temple
