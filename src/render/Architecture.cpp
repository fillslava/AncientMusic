#include "render/Architecture.h"

#include <algorithm>
#include <cmath>

namespace temple {
namespace {
using V = glm::vec3;
constexpr float pi = 3.14159265f;
enum Material {
    Sky, Grass, Pavement, Soapstone, Frieze, Bronze, Lotus, Lattice,
    Limestone, Step, Dark, Sarsen, Bluestone, Rug, Plaster, Red, Glass, Dome, Lamp, Foliage, Roof, Schist, Daylight, Mural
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

    void beam(V a, V b, float bottom, float height, float width, Material m) {
        const V d=b-a;
        box(.5f*(a+b)+up(bottom),{glm::length(d),height,width},m,std::atan2(d.z,d.x));
    }

    // A dancer leaning from the capital under a small canopy of leaves.
    void madanika(V foot, V lean) {
        const V side{-lean.z,0,lean.x};
        const float tilt=lean.x>0 ? -.42f : .42f;
        auto part=[&](float out, float height, float across, V size, Material m) {
            oval(foot+lean*out+side*across+up(height),size,m,tilt);
        };
        part(.02f,.05f,0,{.13f,.045f,.15f},Frieze);
        for (float s : {-1.f,1.f}) part(.07f,.22f,.045f*s,{.045f,.17f,.045f},Schist);
        part(.13f,.41f,.02f,{.085f,.09f,.105f},Schist);
        part(.18f,.55f,-.01f,{.062f,.10f,.075f},Schist);
        part(.21f,.64f,0,{.075f,.05f,.10f},Schist);
        part(.26f,.76f,.02f,{.055f,.068f,.055f},Schist);
        part(.27f,.83f,.02f,{.045f,.05f,.045f},Bronze);
        part(.23f,.58f,.12f,{.03f,.10f,.03f},Schist);
        part(.25f,.72f,-.13f,{.03f,.12f,.03f},Schist);
        for (int i=0;i<11;++i) {
            const float a=pi*(i+.5f)/11;
            part(.30f,.74f+.21f*std::sin(a),.22f*std::cos(a),{.035f,.036f,.036f},i%2 ? Frieze : Soapstone);
        }
        part(.25f,.98f,0,{.13f,.03f,.16f},Frieze);
    }

    // Belur's columned hall. The hall shader paints floor, walls and ceiling. These
    // pieces add everything with real depth.
    void navaranga(const TempleModel& temple) {
        const auto& room=temple.room();
        // Star-cornered platform, seen from outside
        for (int i=0;i<3;++i) {
            const float w=25.2f+1.4f*i, y=-.45f*(i+1);
            // Each side steps outward twice towards its middle.
            for (V s : {V{w,0,w}, V{w+1.5f,0,w*.68f}, V{w*.68f,0,w+1.5f}, V{w+3,0,w*.36f}, V{w*.36f,0,w+3}}) {
                box({0,y,0},{s.x,.36f,s.z},i%2 ? Frieze : Soapstone);
                box({0,y+.36f,0},{s.x+.3f,.086f,s.z+.3f},Frieze);
            }
        }
        for (int i=0;i<5;++i)
            box({14.45f+.46f*i,-1.35f,0},{.5f,1.35f-.25f*(i+1),4.4f},Soapstone);
        for (float s : {-1.f,1.f}) {
            box({0,0,s*12.25f},{25,.72f,.42f},Frieze);
            box({-12.25f,0,s*7.4f},{.42f,.72f,10.2f},Frieze);
            box({12.25f,0,s*7.2f},{.42f,.72f,10.6f},Frieze);
        }
        // East doorway and west shrine: nested frames around an opening
        for (float wall : {1.f,-1.f}) {
            const float x=wall*11.98f;
            for (int i=0;i<5;++i) {
                const float half=1.92f-.17f*i, h=3.72f-.17f*i, in=wall*.13f*(4-i);
                for (float s : {-1.f,1.f}) {
                    box({x-in,0,s*half},{.26f,h,.18f},i%2 ? Frieze : Soapstone);
                    if (i==2) box({x-in-wall*.05f,0,s*half},{.3f,.62f,.3f},Frieze);
                }
                box({x-in,h-.02f,0},{.26f,.18f,2*half+.18f},i%2 ? Frieze : Soapstone);
            }
            box({x-wall*.62f,3.9f,0},{.34f,.2f,4.6f},Frieze);
            box({x-wall*.66f,4.1f,0},{.2f,.36f,3.4f},Soapstone,0,.8f);
            box({x+wall*.01f,0,0},{.08f,3.0f,2.4f},wall>0 ? Daylight : Dark);
            box({x-wall*.45f,0,0},{.7f,.12f,2.9f},Soapstone);
        }
        // Inside the shrine: a pedestal, a flame and a bronze arch of leaves
        box({-11.65f,.12f,0},{.55f,.42f,1.25f},Soapstone);
        box({-11.65f,.54f,0},{.62f,.08f,1.4f},Frieze);
        ring({-11.6f,.62f,0},.13f,.12f,.05f,Bronze,24);
        oval({-11.6f,.80f,0},{.045f,.13f,.045f},Lamp);
        for (int i=0;i<15;++i) {
            const float a=pi*(i-1)/12;
            oval({-11.84f,1.55f+.62f*std::sin(a),.62f*std::cos(a)},{.04f,.075f,.075f},Bronze);
        }
        for (float s : {-1.f,1.f}) box({-11.84f,.62f,s*.66f},{.09f,.80f,.09f},Bronze);
        for (float s : {-1.f,1.f}) {
            // Lamp stands on both sides of the shrine
            V p{-11.0f,0,s*2.35f};
            ring(p,.24f,.22f,.06f,Bronze,24);
            box(p,{.06f,1.05f,.06f},Bronze);
            ring(p+up(1.02f),.19f,.17f,.05f,Bronze,24);
            for (int i=0;i<5;++i)
                oval(p+radial(2*pi*i/5)*.14f+up(1.12f),{.022f,.055f,.022f},Lamp);
        }
        cutaway();

        // Architraves rest on the capitals and tie the rings together.
        const auto& posts=temple.pillars();
        std::vector<V> rings[4];
        for (const auto& p : posts) rings[p.ring-1].push_back({p.position.x,0,p.position.z});
        for (int k=0;k<4;++k) {
            auto& r=rings[k];
            std::sort(r.begin(),r.end(),[](V a,V b){ return std::atan2(a.z,a.x)<std::atan2(b.z,b.x); });
            for (size_t i=0;i<r.size();++i) {
                const V a=r[i], b=r[(i+1)%r.size()];
                beam(a,b,4.5f,.31f,.40f,Soapstone);
                beam(a,b,4.44f,.07f,.27f,Frieze);
            }
        }
        for (int k=0;k<3;++k)
            for (V a : rings[k+1]) {
                V best=rings[k][0];
                for (V b : rings[k]) if (glm::length(b-a)<glm::length(best-a)) best=b;
                beam(a,best,4.52f,.28f,.32f,Soapstone);
            }

        // Lotus dome above the four central pillars, with its hanging bud
        const V eye{0,room.heightM,0};
        const float r=room.domeRadiusM, depth=room.domeDepthM;
        canopy(eye,r,depth,Lotus);
        for (int i=0;i<7;++i) {
            const float t=.215f*i;
            ring(eye+up(depth*std::sin(t)-.13f),r*std::cos(t)+.09f,.20f,.15f,i%2 ? Bronze : Frieze);
        }
        for (int i=0;i<16;++i)
            oval(eye+radial(pi*i/8)*(r+.10f)-up(.05f),{.13f,.075f,.13f},i%2 ? Frieze : Lotus);
        for (int tier=0;tier<4;++tier) {
            const float y=depth-.22f-.24f*tier, w=.40f-.075f*tier;
            ring(eye+up(y),w,w-.02f,.05f,tier%2 ? Frieze : Bronze,32);
            for (int i=0;i<8;++i)
                oval(eye+radial(pi*i/4+tier*.39f)*w*.86f+up(y-.03f),{w*.3f,.07f,w*.3f},Lotus);
        }
        oval(eye+up(depth-1.12f),{.10f,.19f,.10f},Bronze);

        // Bracket figures lean toward the centre from each central pillar.
        for (V p : rings[3]) {
            const V in=-glm::normalize(p);
            float girth=.4f;
            for (const auto& post : posts)
                if (post.ring==4 && std::abs(post.position.x-p.x)+std::abs(post.position.z-p.z)<.01f) girth=post.baseRadiusM;
            for (float turn : {0.f,pi/2,-pi/2}) {
                const V dir{in.x*std::cos(turn)-in.z*std::sin(turn),0,in.x*std::sin(turn)+in.z*std::cos(turn)};
                madanika(p+dir*(girth*1.28f)+up(3.62f),dir);
            }
        }

        // Eight oil lamps hang between the third and second ring.
        for (int i=0;i<8;++i) {
            const V p=radial(pi/8+i*pi/4)*6.9f;
            box(p+up(3.06f),{.018f,1.74f,.018f},Bronze);
            oval(p+up(2.98f),{.20f,.07f,.20f},Bronze);
            ring(p+up(3.0f),.24f,.05f,.04f,Bronze,24);
            for (int j=0;j<6;++j) oval(p+radial(j*pi/3)*.19f+up(3.08f),{.020f,.052f,.020f},Lamp);
        }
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

    void tube(V p, float r, float thick, Material m) {
        auto at=[&](int i, int j) {
            const float b=2*pi*j/12;
            return p+radial(2*pi*i/48)*(r+thick*std::cos(b))+up(thick*std::sin(b));
        };
        for (int i=0;i<48;++i)
            for (int j=0;j<12;++j) quad(at(i,j),at(i+1,j),at(i+1,j+1),at(i,j+1),m);
    }

    // A flat stone roof with sloping eaves and a painted underside
    void slab(float x0, float z0, float x1, float z1, float y) {
        roofs.push_back({x0,z0,x1,z1,y});
        const V mid{.5f*(x0+x1),y,.5f*(z0+z1)}, size{x1-x0,.34f,z1-z0};
        box(mid+up(.02f),size,Step);
        quad({x0,y,z0},{x1,y,z0},{x1,y,z1},{x0,y,z1},Mural);
        const V in[]={{x0,y+.3f,z0},{x1,y+.3f,z0},{x1,y+.3f,z1},{x0,y+.3f,z1}};
        for (int i=0;i<4;++i) {
            auto out=[&](V v) { return v+V{v.x>mid.x ? .62f : -.62f,-.36f,v.z>mid.z ? .62f : -.62f}; };
            const V a=in[i], b=in[(i+1)%4];
            quad(a,b,out(b),out(a),Frieze);
        }
    }

    // Veerabhadra's temple: outer cloister and gates, inner enclosure, halls and shrines
    void lepakshi(const TempleModel& temple) {
        const auto& room=temple.room();
        const float hx=.5f*room.lengthM, hz=.5f*room.widthM;
        box({0,-.3f,0},{2*hx+1.4f,.3f,2*hz+1.4f},Pavement);
        for (int i=0;i<70;++i) {
            // The temple stands on a low hump of bare granite.
            const float a=i*2.399f, r=66+34*std::abs(std::sin(i*7.1f)), w=1.4f+2.6f*std::abs(std::sin(i*3.7f));
            oval(radial(a)*r,{w*1.5f,w*.42f,w},Schist,.1f*std::sin(i*5.f));
        }
        auto wall=[&](float x0, float z0, float x1, float z1, float h) {
            const V p{.5f*(x0+x1),0,.5f*(z0+z1)}, size{x1-x0,h,z1-z0};
            box(p,size,Limestone);
            box(p,size+V{.16f,.5f-h,.16f},Frieze);
            box(p+up(h),size+V{.24f,.16f-h,.24f},Step);
        };
        const float north=6.4f, side=3.7f;
        for (float s : {-1.f,1.f}) {
            wall(s<0 ? -hx-.6f : north,-hz-.6f,s<0 ? -north : hx+.6f,-hz,4.3f);
            for (float e : {-1.f,1.f}) {
                const float x0=e<0 ? -hx-.6f : hx, z0=s<0 ? -hz : side, z1=s<0 ? -side : hz;
                wall(x0,z0,x0+.6f,z1,4.3f);
            }
        }
        wall(-hx-.6f,hz,hx+.6f,hz+.6f,4.3f);

        for (const auto& s : temple.solids()) {
            const V mid{.5f*(s.x0+s.x1),0,.5f*(s.z0+s.z1)}, size{s.x1-s.x0,s.height,s.z1-s.z0};
            if (s.kind==Solid::Kind::Wall) wall(s.x0,s.z0,s.x1,s.z1,s.height);
            if (s.kind!=Solid::Kind::Shrine) continue;
            box(mid,size,Soapstone);
            box(mid,{size.x+.24f,.42f,size.z+.24f},Frieze);
            // The great shrine opens to the north, the others towards the middle.
            const bool great=size.z>8;
            const V dir=great ? V{0,0,-1} : V{mid.x>0 ? -1.f : 1.f,0,0}, across{-dir.z,0,dir.x};
            const V door=mid+dir*(.5f*(great ? size.z : size.x));
            const float angle=std::atan2(dir.z,dir.x), top=std::min(2.9f,s.height-.7f);
            box(door+dir*.02f,{.1f,top,1.3f},Dark,angle);
            for (int i=0;i<4;++i) {
                const float half=.72f+.15f*i, out=.10f+.05f*(3-i);
                for (float e : {-1.f,1.f}) box(door+dir*.06f+across*(e*half),{out*2,top+.13f*i,.14f},i%2 ? Frieze : Soapstone,angle);
                box(door+dir*.06f+up(top+.13f*i),{out*2,.13f,2*half+.14f},i%2 ? Frieze : Soapstone,angle);
            }
            box(door+dir*.35f,{.6f,.14f,1.9f},Soapstone,angle);
            for (float e : {-1.f,1.f}) {
                const V lamp=door+dir*.55f+across*(1.25f*e);
                box(lamp,{.05f,1.0f,.05f},Bronze);
                ring(lamp+up(1.0f),.15f,.13f,.04f,Bronze,16);
                oval(lamp+up(1.1f),{.03f,.07f,.03f},Lamp);
            }
        }

        // The seven-headed serpent shelters a black linga in its coils.
        for (const auto& s : temple.solids()) {
            if (s.kind!=Solid::Kind::Sculpture) continue;
            const V p{.5f*(s.x0+s.x1),0,.5f*(s.z0+s.z1)};
            oval(p+up(.12f),{2.3f,.72f,2.2f},Schist);
            for (int k=0;k<3;++k) tube(p+up(.72f+.40f*k),1.52f-.17f*k,.25f,Schist);
            ring(p+up(1.55f),.62f,.6f,.22f,Dark,32);
            box(p+up(1.2f),{.62f,.9f,.62f},Dark);
            oval(p+up(2.1f),{.33f,.62f,.33f},Dark);
            for (int i=0;i<12;++i) {
                const float t=i/11.f; // The neck rises behind the linga.
                oval(p+V{-1.05f+.28f*t*t,1.6f+1.35f*t,0},{.26f,.22f,.34f+.32f*t},Schist);
            }
            oval(p+V{-.82f,3.1f,0},{.15f,.80f,1.02f},Schist);
            for (int i=-3;i<=3;++i) {
                const float a=i*.36f;
                const V head=p+V{-.62f,3.02f+.86f*std::cos(a),1.12f*std::sin(a)};
                oval(head,{.24f,.21f,.155f},Schist,-.3f);
                oval(head+V{-.08f,-.2f,0},{.13f,.30f,.18f},Schist);
                for (float e : {-1.f,1.f}) oval(head+V{.15f,.06f,.085f*e},{.03f,.03f,.03f},Dark);
            }
        }
        nandi({62,0,-38}); // In truth he rests some way down the road.
        for (const auto& p : temple.pillars()) {
            if (!p.hanging) continue;
            // A cloth lies under the pillar that touches no floor.
            box({p.position.x+.12f,0,p.position.z+.1f},{.86f,.014f,.52f},Red,.35f);
        }
        // Swing
        {
            const V p{-33,0,-9};
            box(p+up(.62f),{1.9f,.09f,.8f},Bronze);
            for (float x : {-1.f,1.f}) for (float z : {-1.f,1.f}) box(p+V{.88f*x,.66f,.34f*z},{.03f,3.7f,.03f},Bronze);
        }
        cutaway();

        // Beams rest on neighbouring pillars. The marriage hall was never roofed.
        const auto& posts=temple.pillars();
        for (const auto& a : posts) {
            if (a.shape=="Wedding Pillar") continue;
            const PillarSpec *right=nullptr, *below=nullptr;
            for (const auto& b : posts) {
                if (b.heightM!=a.heightM || b.ringName!=a.ringName) continue;
                const float dx=b.position.x-a.position.x, dz=b.position.z-a.position.z;
                if (std::abs(dz)<.1f && dx>.1f && dx<6.1f && (!right || b.position.x<right->position.x)) right=&b;
                if (std::abs(dx)<.1f && dz>.1f && dz<6.1f && (!below || b.position.z<below->position.z)) below=&b;
            }
            const V p{a.position.x,0,a.position.z};
            const float w=std::min(.42f,1.5f*a.baseRadiusM);
            for (const auto* b : {right,below})
                if (b) beam(p,{b->position.x,0,b->position.z},a.heightM,.3f,w,Frieze);
            // Brackets spread the load below every crossing.
            for (float turn : {0.f,pi/2}) box(p+up(a.heightM-.16f),{3.3f*a.baseRadiusM,.17f,1.3f*a.baseRadiusM},Soapstone,turn);
        }
        const float low=2.8f, high=4.2f;
        slab(-hx,-hz,-6.2f,-43.4f,low);
        slab(6.2f,-hz,hx,-43.4f,low);
        slab(-hx,43.4f,hx,hz,low);
        for (float s : {-1.f,1.f}) {
            const float x0=s<0 ? -hx : 37.4f, x1=s<0 ? -37.4f : hx;
            slab(x0,-43.4f,x1,-3.5f,low);
            slab(x0,3.5f,x1,43.4f,low);
            slab(x0,-3.5f,x1,3.5f,4.4f);
        }
        slab(-11.8f,-22.7f,11.8f,6.5f,high);
        slab(-14.6f,6.5f,14.6f,38.4f,high);
        slab(-6.1f,-hz,6.1f,-40.0f,4.4f);
        slab(-6.1f,-30.9f,6.1f,-25.1f,4.4f);
        slab(-36.6f,-12.6f,-29.4f,-5.4f,4.7f);
        for (V c : {V{28,0,-36},V{28,0,-24},V{28,0,-12},V{28,0,11.5f},V{28,0,22.5f},V{-28,0,-36},V{-28,0,-24}})
            slab(c.x-4.9f,c.z-4.9f,c.x+4.9f,c.z+4.9f,high);
        slab(24.4f,28.1f,31.6f,42.9f,high);
        // A stone lotus over the dance floor
        for (int i=0;i<5;++i) ring({0,high-.05f-.045f*i,-8},2.5f-.5f*i,.22f,.05f,i%2 ? Bronze : Lotus);
        oval({0,high-.28f,-8},{.24f,.16f,.24f},Bronze);

        // Gate and shrine towers in shrinking storeys
        auto tower=[&](V p, float w, float d, int storeys, bool dome) {
            for (int i=0;i<storeys;++i) {
                const float k=1-.15f*i;
                box(p,{w*k,1.0f,d*k},Limestone,0,.93f);
                box(p+up(1.0f),{w*k+.3f,.2f,d*k+.3f},Frieze,0,.92f);
                for (int j=-2;j<=2;++j)
                    for (float s : {-1.f,1.f}) {
                        box(p+V{.21f*w*k*j,1.2f,.46f*d*k*s},{.13f*w*k,.36f,.3f},Step,0,.7f);
                        box(p+V{.46f*w*k*s,1.2f,.21f*d*k*j},{.3f,.36f,.13f*d*k},Step,0,.7f);
                    }
                p+=up(1.2f);
            }
            if (dome) {
                const float r=.5f*std::min(w,d)*(1-.15f*storeys);
                ring(p,r,.3f,.4f,Frieze,8);
                canopy(p+up(.3f),r*1.06f,r*.95f,Step);
                oval(p+up(.4f+r*1.02f),{.16f,.38f,.16f},Bronze);
            }
        };
        tower({0,4.7f,-46.2f},11.6f,10.2f,3,false);
        tower({0,4.7f,-28},11.4f,5.2f,2,false);
        for (float s : {-1.f,1.f}) tower({s*41.7f,4.7f,0},7.6f,6.4f,2,false);
        tower({0,4.55f,26.8f},5.6f,6.4f,3,true);
        for (float s : {-1.f,1.f}) tower({s*10.1f,4.55f,15.2f},3.2f,4.2f,2,true);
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
    if (temple.presetId()==TemplePresetId::Belur42) {
        b.navaranga(temple);
        return b;
    }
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
        case TemplePresetId::Lepakshi: b.lepakshi(temple); break;
        default: break;
    }
    return b;
}

} // namespace temple
