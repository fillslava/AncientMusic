#pragma once

namespace temple::shaders {

// ============================================================================
// 1. 3D Temple Pillar Shader with Live Vertical Sound-Wave Displacement & Glow
// ============================================================================
inline const char* kPillarVert = R"(
#version 330 core
layout (location = 0) in vec3 aPos;
layout (location = 1) in vec3 aNormal;
layout (location = 2) in float aHeightNorm; // [0..1] along pillar height

uniform mat4 uViewProj;
uniform vec3 uPillarOrigin;
uniform int uPillarIndex;
uniform int uMaxPillars;
uniform sampler2D uWaveTex;   // R32F texture: width=64 (height tier), height=uMaxPillars
uniform float uWaveScale;

out vec3 vWorldPos;
out vec3 vNormal;
out float vHeightNorm;
out float vWaveVal;

void main() {
    // One texel per mesh ring. Only the rasterizer interpolates between tiers.
    int tier = int(round(aHeightNorm * float(textureSize(uWaveTex, 0).x - 1)));
    int row = clamp(uPillarIndex, 0, uMaxPillars - 1);
    float wave = texelFetch(uWaveTex, ivec2(tier, row), 0).r;
    vWaveVal = wave;
    vHeightNorm = aHeightNorm;

    // Limit excursions on narrow shafts so troughs cannot invert the mesh.
    float radius = length(aPos.xz);
    float offset = min(uWaveScale, 0.5 * radius) * wave / (1.0 + abs(wave));
    vec3 displaced = aPos;
    displaced.xz += aPos.xz * (offset / max(radius, 1e-5));
    vec3 worldPos = uPillarOrigin + displaced;

    vWorldPos = worldPos;
    vNormal = normalize(aNormal);
    gl_Position = uViewProj * vec4(worldPos, 1.0);
}
)";

// Inside the hall, render the five bays on each side and a coffered ceiling.
// From above, the shell falls away to expose the instrument.
inline const char* kHallVert = R"(
#version 330 core
uniform mat4 vp;
out vec3 p;
flat out int face;
void main(){
    int k[6]=int[](0,1,2,2,1,3);
    int i=k[gl_VertexID%6];
    vec2 uv=vec2(i%2,i/2);
    face=gl_VertexID/6;
    vec2 v=24.*uv-12.;
    if(face<2) p=vec3(v.x,face==0?-.003:4.8,v.y);
    else if(face<4) p=vec3(v.x,4.8*uv.y,face==2?12.:-12.);
    else p=vec3(face==4?12.:-12.,4.8*uv.y,v.x);
    gl_Position=vp*vec4(p,1.);
}
)";

inline const char* kHallFrag = R"(
#version 330 core
uniform vec3 eye;
uniform vec3 columns[42];
in vec3 p;
flat in int face;
out vec4 FragColor;
// The loudest pillars light the stone around them.
uniform vec4 lamps[16]; // x, z, strength
uniform vec3 lampColors[16];
vec3 lampLight(vec3 at, vec3 normal){
    vec3 sum=vec3(0.);
    for(int i=0;i<16;++i){
        if(lamps[i].z<=0.) break;
        vec2 d=lamps[i].xy-at.xz;
        float r2=dot(d,d);
        vec3 dir=normalize(vec3(d.x,1.7-at.y,d.y));
        sum+=lampColors[i]*lamps[i].z/(.8+r2)*(.4+.6*max(0.,dot(normal,dir)));
    }
    return sum;
}
float hash(vec2 p) {
    vec3 q=fract(p.xyx*vec3(.1031,.103,.0973));
    q+=dot(q,q.yzx+33.33);
    return fract((q.x+q.y)*q.z);
}
float noise(vec2 p) {
    vec2 i=floor(p),f=fract(p);
    f=f*f*(3.-2.*f);
    return mix(mix(hash(i),hash(i+vec2(1,0)),f.x),
               mix(hash(i+vec2(0,1)),hash(i+vec2(1)),f.x),f.y);
}
float line(float d,float w){return 1.-smoothstep(w,w+max(.001,fwidth(d)),abs(d));}
float lotus(vec2 q){
    float r=length(q), a=atan(q.y,q.x);
    float petals=0.;
    for(int i=1;i<=3;i++){
        float f=float(i);
        float l=abs(r-(f*.24+.09*cos(a*8.*f)));
        petals+=line(l,.009)+.45*line(r-f*.245-.106,.012);
    }
    return petals+line(r-.96,.018)+line(r-.91,.008)+line(r-.13,.018);
}
void main() {
    vec2 uv=face<2?p.xz:vec2(face<4?p.x:p.z,p.y);
    float grit=.55*noise(uv*1.6)+.25*noise(uv*11.)+.13*noise(uv*52.)+.07*noise(uv*260.);
    vec3 sun=vec3(1.,.729,.391);
    vec3 stone=vec3(.20,.183,.16)*(.48+grit);
    vec3 c=stone;
    if(face==0){
        vec2 tile=p.xz/vec2(1.2,.8);
        vec2 edge=.5-abs(fract(tile)-.5);
        float seam=min(edge.x,edge.y);
        float r=length(p.xz);
        float trim=line(r-2.28,.03)+line(r-2.12,.012)+line(r-2.02,.024);
        float ao=1.,shadow=1.;
        for(int i=0;i<42;i++){
            vec2 q=p.xz-columns[i].xy;
            float radius=columns[i].z;
            float d=max(abs(q.x),abs(q.y))-radius*1.4;
            ao=min(ao,.23+.77*smoothstep(-.02,1.08,d));
            float t=clamp(dot(q,vec2(-.83,.56)),0.,6.);
            shadow=min(shadow,.15+.85*smoothstep(radius*.7,radius*1.28+.17*t,
                        length(q-vec2(-.83,.56)*t)));
        }
        float beam=pow(.5+.5*cos((p.x*.63+p.z)*2.65),3.);
        vec3 refl=normalize(p-eye);
        float sheen=pow(max(0.,dot(refl,normalize(vec3(.83,-.27,-.55)))),12.);
        c=stone*(.88+.22*hash(floor(tile))-.64*line(seam,.004));
        c+=sun*(.14*trim+.065*lotus(uv*.52)*(1.-smoothstep(1.8,2.,r)));
        c+=sun*(.13+.34*beam+.29*sheen)*shadow*(.45+grit)*(.65+.027*p.x);
        c*=ao;
        // Pools of light below the eight hanging lamps
        float sector=.785398,turn=atan(p.z,p.x)-.392699;
        turn-=sector*floor(turn/sector+.5);
        vec2 pool=r*vec2(cos(turn),sin(turn))-vec2(6.9,0.);
        c+=stone*vec3(1.5,.86,.36)*exp(-.45*dot(pool,pool))*ao;
        c+=(stone+.05)*lampLight(p,vec3(0,1,0))*2.6*ao;
    } else if(face==1){
        if(length(p.xz)<1.5) discard; // Open to the lotus dome
        vec2 bay=mod(uv+2.4,4.8)-2.4;
        float border=max(abs(bay.x),abs(bay.y));
        float carving=lotus(bay*.52);
        c=stone*(.55+.48*carving+.12*cos(36.*length(bay)));
        c+=sun*(.13*carving+.08*line(border-2.1,.04));
        c*=1.-.53*smoothstep(2.12,2.18,border);
        c+=c*lampLight(p,vec3(0,-1,0))*2.;
    } else {
        vec2 bay=vec2(mod(uv.x+2.4,4.8)-2.4,p.y-2.42);
        vec2 frame=abs(bay)-vec2(1.80,1.37);
        float b=max(frame.x,frame.y);
        vec2 q=fract(bay/.36)-.5;
        float opening=min(length(q)-.16,abs(q.x)+abs(q.y)-.31);
        opening=min(opening,length(.5-abs(q))-.094);
        float lattice=1.-smoothstep(-.02,.024,opening);
        float halo=.65+.35*noise(uv*.7);
        c=stone*(.69+.22*cos(52.*b)+.35*line(b-.16,.02));
        if(b<0.) c=stone*(.48+.65*line(opening-.04,.025))+
            vec3(1.32,1.06,.68)*lattice*halo*(.86+.25*bay.y);
        c+=sun*.27*exp(-1.85*max(b,0.))*halo;
        if(p.y<.85||p.y>4.1) c=stone*(.74+.28*cos(42.*p.y));
        c+=stone*lampLight(p,vec3(0))*2.;
    }
    float haze=1.-exp(-.027*distance(p,eye));
    FragColor=vec4(mix(c,vec3(.49,.365,.238),haze),1.);
}
)";

inline const char* kPillarFrag = R"(
#version 330 core
in vec3 vWorldPos;
in vec3 vNormal;
in float vHeightNorm;
in float vWaveVal;

uniform vec3 uCameraPos;
uniform vec3 uBaseColor;
uniform float uEnvelope;
uniform float uSelected;
uniform int uSite;
uniform vec3 uPillarOrigin;
uniform float uHeight;
uniform int uTierCount;
uniform vec4 uTiers[12];     // Low, high, half width in metres, sides
uniform vec4 uTierLight[12]; // Glow of a tier that was struck by itself
uniform sampler2D uGround;   // Daylight of Lepakshi, see SiteShaders.h
uniform vec4 uGroundMap;
uniform float uRoofed;
float rockHash(vec3 p) {
    vec3 a=fract(p*vec3(.1031,.1030,.0973));
    a+=dot(a,a.yzx+33.33);
    return fract((a.x+a.y)*a.z);
}
float rockNoise(vec3 p) {
    vec3 q=floor(p), t=fract(p);
    t=t*t*(3.-2.*t);
    vec3 u=vec3(1,0,0),v=u.zxy,w=u.yzx;
    return mix(mix(mix(rockHash(q),rockHash(q+u),t.x),
                   mix(rockHash(q+v),rockHash(q+u+v),t.x),t.y),
               mix(mix(rockHash(q+w),rockHash(q+w+u),t.x),
                   mix(rockHash(q+w+v),rockHash(q+1.),t.x),t.y),t.z);
}
float limb(vec2 p, vec2 a, vec2 b, float ra, float rb) {
    vec2 d=b-a;
    float t=clamp(dot(p-a,d)/dot(d,d),0.,1.);
    return length(p-a-d*t)-mix(ra,rb,t);
}
float blend(float a, float b) {
    float h=clamp(.5+.5*(b-a)/.07,0.,1.);
    return mix(b,a,h)-.07*h*(1.-h);
}
// Outline of a temple dancer, about two units tall
float dancer(vec2 p) {
    float d=limb(p,vec2(-.17,.36),vec2(.21,.39),.085,.085);           // Shoulders
    d=blend(d,limb(p,vec2(.02,.36),vec2(-.01,.12),.155,.095));        // Chest to waist
    d=blend(d,limb(p,vec2(-.13,-.03),vec2(.06,-.02),.145,.14));       // Hips
    d=blend(d,limb(p,vec2(.08,-.08),vec2(.13,-.48),.135,.085));       // Standing leg
    d=blend(d,limb(p,vec2(.13,-.48),vec2(.07,-.86),.085,.055));
    d=min(d,limb(p,vec2(.06,-.90),vec2(.20,-.91),.045,.035));
    d=blend(d,limb(p,vec2(-.14,-.08),vec2(-.38,-.36),.13,.085));      // Bent leg
    d=blend(d,limb(p,vec2(-.38,-.36),vec2(-.17,-.72),.08,.05));
    d=min(d,limb(p,vec2(-.17,-.76),vec2(-.30,-.80),.045,.032));
    d=min(d,limb(p,vec2(.21,.39),vec2(.44,.20),.068,.05));            // Raised arm
    d=min(d,limb(p,vec2(.44,.20),vec2(.47,.55),.05,.035));
    d=min(d,length((p-vec2(.46,.62))*vec2(1.3,1.))-.06);
    d=min(d,limb(p,vec2(-.17,.36),vec2(-.42,.18),.066,.05));          // Hand on the hip
    d=min(d,limb(p,vec2(-.42,.18),vec2(-.22,.03),.048,.035));
    d=min(d,limb(p,vec2(.03,.44),vec2(.04,.54),.055,.055));
    d=min(d,length((p-vec2(.05,.62))*vec2(1.12,1.))-.115);             // Head, crown, earrings
    d=min(d,limb(p,vec2(.05,.74),vec2(.06,.94),.095,.03));
    return min(d,min(length(p-vec2(-.09,.58)),length(p-vec2(.19,.59)))-.04);
}
uniform float uSympathetic;
uniform vec3 uPitchColor;
// The loudest pillars light the stone around them.
uniform vec4 lamps[16]; // x, z, strength
uniform vec3 lampColors[16];
vec3 lampLight(vec3 at, vec3 normal){
    vec3 sum=vec3(0.);
    for(int i=0;i<16;++i){
        if(lamps[i].z<=0.) break;
        vec2 d=lamps[i].xy-at.xz;
        float r2=dot(d,d);
        if(r2<1.) continue; // Its own light is drawn below
        vec3 dir=normalize(vec3(d.x,1.7-at.y,d.y));
        sum+=lampColors[i]*lamps[i].z/(.8+r2)*(.4+.6*max(0.,dot(normal,dir)));
    }
    return sum;
}

out vec4 FragColor;

void main() {
    vec3 N = normalize(vNormal);
    vec3 V = normalize(uCameraPos - vWorldPos);
    vec3 key = normalize(vec3(12., 3.8, -8.) - vWorldPos);
    vec3 fill = normalize(vec3(-8.0, 3.0, 6.0));
    vec3 warm = vec3(1.0, 0.86, 0.65);
    vec3 cool = vec3(0.60, 0.78, 1.0);
    float ndl = max(dot(N, key), 0.0);
    float ndf = max(dot(N, fill), 0.0);
    float grazing = 1.0 - clamp(dot(N, V), 0.0, 1.0);
    float fresnel = 0.04 + 0.96 * pow(grazing, 5.0);

    // Broad stone sheen with a tighter glint on the polished moldings.
    float nh = max(dot(N, normalize(key + V)), 0.0);
    float sheen = 0.14 * pow(nh, 12.0) + 0.36 * pow(nh, 72.0);
    float fillSpec = pow(max(dot(N, normalize(fill + V)), 0.0), 36.0);
    vec3 stone = uBaseColor * (0.28 + warm * (0.86 * ndl) + cool * (0.46 * ndf));
    stone += warm * sheen * ndl + cool * (0.20 * fillSpec * ndf + 0.32 * fresnel);
    vec3 seed=fract(vWorldPos*vec3(21.3,25.9,37.7));
    seed+=dot(seed,seed.zxy+19.2);
    float grain=fract((seed.x+seed.y)*seed.z);
    float veins=sin(vWorldPos.y*25.+sin(vWorldPos.z*17.)+sin(vWorldPos.x*18.));
    float polish=smoothstep(.31,.38,vHeightNorm)*(1.-smoothstep(.75,.89,vHeightNorm));
    stone *= (.65+.12*grain+.032*veins-.16*polish);
    vec3 R=reflect(-V,N);
    float windows=pow(abs(cos(atan(R.x,R.z)*8.)),16.)*exp(-4.*abs(R.y-.125));
    stone+=vec3(1.,.84,.59)*windows*(.13+.48*polish);
    stone *= mix(.35,1.,smoothstep(.0,.13,vHeightNorm))*(1.-.38*smoothstep(.78,1.,vHeightNorm));
    stone=mix(stone,vec3(.49,.365,.238),1.-exp(-.027*distance(uCameraPos,vWorldPos)));

    if(uSite>=2) {
        float daylight=max(0.,dot(N,normalize(vec3(-.65,1.,.95))));
        vec3 base=vec3(.76,.67,.53);
        if(uSite==3) {
            float grain3=.43*rockNoise(vWorldPos*1.5)+.28*rockNoise(vWorldPos*5.7)
                        +.18*rockNoise(vWorldPos*18.)+.11*rockNoise(vWorldPos*68.);
            base=vec3(.547,.51,.444)*(.3+1.35*grain3);
            base+=vec3(.17,.18,.07)*smoothstep(.59,.7,grain3);
            veins=0.;
        } else if(uSite==4) {
            base=mix(vec3(.81,.758,.668),vec3(.42,.255,.19),.5*polish);
            if(abs(vHeightNorm-.088)<.005 || abs(vHeightNorm-.889)<.005) base=vec3(.71,.43,.14);
        }
        vec3 light=vec3(.54,.56,.63)+vec3(.64,.565,.44)*daylight;
        if(uSite==5) {
            float coarse=.5*rockNoise(vWorldPos*2.1)+.3*rockNoise(vWorldPos*9.)+.2*rockNoise(vWorldPos*41.);
            base=vec3(.64,.565,.48)*(.55+.85*coarse);
            veins=0.;
            vec3 q=vWorldPos-uPillarOrigin;
            for(int i=0;i<uTierCount;++i) {
                vec4 t=uTiers[i];
                if(vHeightNorm<t.x || vHeightNorm>=t.y) continue;
                bool flatX=abs(N.x)>.985, flatZ=abs(N.z)>.985;
                float tall=.5*(t.y-t.x)*uHeight, up=(vHeightNorm-.5*(t.x+t.y))*uHeight;
                float across=flatX?q.z*sign(N.x):q.x*sign(-N.z);
                float fine=1.-smoothstep(.012,.05,fwidth(up)+fwidth(across));
                if(fine<=0.) {
                } else if(t.w!=4.) {
                    // Eight-sided and fluted blocks carry ribs with hanging garlands.
                    float turn=atan(q.z,q.x), swag=abs(sin(turn*8.));
                    float hang=up-(.62*tall-.30*tall*swag);
                    base*=1.+fine*(.13*cos(turn*64.)*step(hang,-.02)-.30*(1.-smoothstep(.008,.02,abs(hang)))
                                   +.14*cos(up*95.)*step(.72*tall,abs(up)));
                } else if(flatX || flatZ) {
                    float e=min(t.z-abs(across),tall-abs(up));
                    float carve=-.32*smoothstep(.026,.032,e)*(1.-smoothstep(.048,.054,e));
                    float size=min(tall-.10,(t.z-.09)*1.75);
                    if(tall>.25 && size>.1) {
                        // A dancer in relief under an arch of petals
                        vec2 u=vec2(across,up)/size;
                        float arch=length(vec2(u.x*1.02,max(0.,u.y-.36)))-.58;
                        float inside=1.-smoothstep(-.02,.02,arch);
                        carve-=.20*inside*smoothstep(-.98,-.94,u.y);
                        carve+=.16*smoothstep(.0,.03,arch)*(1.-smoothstep(.09,.12,arch))*step(-.9,u.y)
                              *(.55+.45*cos(26.*atan(u.x,max(.001,u.y-.36))+26.*min(0.,u.y-.36)));
                        if(rockHash(vec3(i,flatX?3:7,floor(uPillarOrigin.x*3.+uPillarOrigin.z*5.)+sign(N.x+N.z)))>.5) u.x=-u.x;
                        float d=dancer(u);
                        vec2 slope=vec2(dancer(u+vec2(.01,0.))-d,dancer(u+vec2(0.,.01))-d)*100.;
                        float body=1.-smoothstep(-.012,.012,d), round=smoothstep(-.13,0.,d);
                        carve=mix(carve-.22*(1.-smoothstep(0.,.11,d)),
                                  .30+.50*round*dot(slope,vec2(-.55,.75))-.18*round
                                  -.10*step(.55,fract(u.y*13.))*step(abs(u.y+.07),.11),body);
                    } else if(e>.06) {
                        // Low blocks: a row of lotus petals
                        float w=fract(across/.17+.5)-.5, v=(up+tall)/(2.*tall);
                        float petal=abs(w)-.44*sqrt(max(0.,1.-v*v));
                        carve+=.16*(1.-smoothstep(-.10,-.02,petal))-.22*(1.-smoothstep(.0,.05,abs(petal)));
                    }
                    base*=1.+fine*carve;
                }
                base*=mix(.55,1.,smoothstep(0.,.02,min(vHeightNorm-t.x,t.y-vHeightNorm)));
                break;
            }
            vec4 day=texture(uGround,(vWorldPos.xz+N.xz*.3)*uGroundMap.xy+uGroundMap.zw);
            float direct=texture(uGround,(vWorldPos.xz+vec2(.65,-.95)*vWorldPos.y)*uGroundMap.xy+uGroundMap.zw).r;
            float open=mix(1.-.35*(1.-day.g),day.g,uRoofed);
            light=mix(vec3(.62,.54,.44),vec3(.54,.56,.62),day.g)*open*(.80+.2*N.y+.22*max(0.,dot(N,V)))+vec3(.075,.056,.04)
                 +vec3(.80,.68,.50)*daylight*mix(1.-.3*(1.-direct),direct,uRoofed);
        }
        if(uSite==4) veins*=.24;
        stone=base*light*(.83+.25*grain+.047*veins);
        stone*=mix(.53,1.,smoothstep(0.,.39,vWorldPos.y));
        stone=mix(stone,vec3(.89,.84,.72),1.-exp(-(uSite==5?.004:.005)*distance(uCameraPos,vWorldPos)));
    }
    if(uCameraPos.y>12. && uSite==1)
        stone=mix(stone,uBaseColor*(.46+.47*max(N.y,0.)),.75);
    // Keep selection and sympathetic cues on the edges, clear of the wave peaks.
    stone += (uSelected * vec3(1.0, 0.78, 0.28) + uSympathetic * vec3(0.15, 1.0, 0.62))
           * (0.065 + 0.54 * grazing * grazing);

    // Leave nodes dark. Follow the signed signal, smoothing transitions at pixel scale.
    float amplitude = abs(vWaveVal);
    float aa = max(0.012, 0.5 * fwidth(vWaveVal));
    float band = smoothstep(0.04, 0.28 + aa, amplitude);
    float core = smoothstep(0.28, 0.80 + aa, amplitude);
    // Crests are bright and troughs deep, both in the color of the note.
    vec3 crest = mix(uPitchColor, vec3(1., .94, .82), .28);
    vec3 trough = uPitchColor * uPitchColor * .30 + vec3(.02, .03, .07);
    vec3 wave = mix(trough, crest, smoothstep(-aa, aa, vWaveVal));
    // Tint the stone instead of covering it, so the carving stays readable.
    float relief = dot(stone, vec3(.36, .42, .22));
    vec3 color = mix(stone, wave * (.05 + 1.75 * relief), band * (.40 + .28 * core));
    color += wave * core * .03;
    // A ringing pillar glows in the color of its pitch, mostly along grazing edges.
    float heat = uEnvelope * (2. - uEnvelope);
    if (uSite >= 2) heat *= .55; // Daylight leaves less room above the stone
    color += stone * lampLight(vWorldPos, N) * 2.2;
    color *= 1. + heat * (.15 + .85 * uPitchColor);
    color += uPitchColor * heat * (.015 + .46 * pow(grazing, 1.8));
    // A tier that was struck alone lights up between its two edges.
    for(int i=0;i<uTierCount;++i)
        if(uTierLight[i].a>0. && vHeightNorm>=uTiers[i].x && vHeightNorm<uTiers[i].y) {
            float a=uTierLight[i].a;
            color=color*(1.+a*(.3+1.1*uTierLight[i].rgb))+uTierLight[i].rgb*a*(.05+.40*pow(grazing,1.6));
            break;
        }
    FragColor = vec4(color, 1.0);
}
)";

// ============================================================================
// 2. Simple Colored Line / Architecture / Wavefront Shader
// ============================================================================
inline const char* kBasicVert = R"(
#version 330 core
layout (location = 0) in vec3 aPos;
uniform mat4 uViewProj;
uniform mat4 uModel;
out vec3 vWorldPos;
void main() {
    vec4 wp = uModel * vec4(aPos, 1.0);
    vWorldPos = wp.xyz;
    gl_Position = uViewProj * wp;
}
)";

inline const char* kBasicFrag = R"(
#version 330 core
in vec3 vWorldPos;
uniform vec4 uColor;
out vec4 FragColor;
void main() {
    float distSq = dot(vWorldPos.xz, vWorldPos.xz);
    float fade = max(0.67, 1.0 / (1.0 + 0.001 * distSq));
    FragColor = vec4(uColor.rgb * fade, uColor.a);
}
)";

// ============================================================================
// 3. Light drawn in the air: playheads, wavefronts, sun shafts and dust
// ============================================================================
inline const char* kLightVert = R"(
#version 330 core
layout (location = 0) in vec3 position;
layout (location = 1) in vec4 color;
uniform mat4 vp;
out vec4 tint;
void main(){
    tint=color;
    gl_Position=vp*vec4(position,1.);
}
)";

inline const char* kLightFrag = R"(
#version 330 core
in vec4 tint;
out vec4 color;
void main(){ color=tint; }
)";

inline const char* kDustVert = R"(
#version 330 core
uniform mat4 vp;
uniform vec3 eye;
uniform float time;
out float bright;
float hash(float n){ return fract(sin(n*127.1)*43758.5453); }
void main(){
    float n=float(gl_VertexID);
    vec3 seed=vec3(hash(n),hash(n+.31),hash(n+.67));
    vec3 drift=vec3(.021*sin(n),-.012-.016*seed.x,.019*cos(n*1.7))*time;
    // Motes live in a box that follows the listener and wrap at its edges.
    vec3 box=vec3(9.,4.2,9.);
    vec3 p=eye+box*(fract(seed+(drift-eye)/box)-.5);
    float d=distance(p,eye);
    bright=(.35+.65*seed.z)*smoothstep(4.5,2.,d)*smoothstep(.25,.8,d)*(.6+.4*sin(time*.7+n));
    gl_Position=vp*vec4(p,1.);
    gl_PointSize=clamp(5.*seed.y/d,1.,4.);
}
)";

inline const char* kDustFrag = R"(
#version 330 core
in float bright;
out vec4 color;
void main(){
    float r=length(gl_PointCoord-.5);
    color=vec4(1.,.82,.55,.30*bright*smoothstep(.5,.1,r));
}
)";

// ============================================================================
// 4. Finishing: glow around bright parts, soft highlights, gentle vignette
// ============================================================================
inline const char* kScreenVert = R"(
#version 330 core
out vec2 uv;
void main(){
    uv=vec2((gl_VertexID<<1)&2,gl_VertexID&2);
    gl_Position=vec4(uv*2.-1.,0.,1.);
}
)";

inline const char* kBlurFrag = R"(
#version 330 core
in vec2 uv;
uniform sampler2D image;
uniform vec2 stride;
uniform float threshold;
out vec4 color;
vec3 tap(vec2 at){
    vec3 c=min(texture(image,at).rgb,vec3(6.));
    if(threshold<=0.) return c;
    float peak=max(c.r,max(c.g,c.b));
    return c*max(0.,peak-threshold)/max(peak,.0001);
}
void main(){
    vec3 sum=tap(uv)*.227027;
    sum+=(tap(uv+stride*1.384615)+tap(uv-stride*1.384615))*.316216;
    sum+=(tap(uv+stride*3.230769)+tap(uv-stride*3.230769))*.070270;
    color=vec4(sum,1.);
}
)";

inline const char* kFinishFrag = R"(
#version 330 core
in vec2 uv;
uniform sampler2D image;
uniform sampler2D near;
uniform sampler2D wide;
uniform float vignette;
uniform float exposure;
out vec4 color;
void main(){
    vec4 scene=texture(image,uv);
    // Dusk behind the open cutaway view
    vec3 dusk=mix(vec3(.235,.165,.125),vec3(.030,.044,.078),smoothstep(0.,.95,uv.y));
    vec3 c=scene.rgb+dusk*(1.-clamp(scene.a,0.,1.));
    c+=texture(near,uv).rgb*.55+texture(wide,uv).rgb*.50;
    c*=exposure;
    // Straight up to 0.7, then a shoulder that keeps the hue of bright light
    float peak=max(c.r,max(c.g,c.b));
    if(peak>.7) c*=(.7+.3*(1.-exp(-(peak-.7)/.55)))/peak;
    c*=1.-vignette*dot(uv-.5,uv-.5);
    float grain=fract(sin(dot(gl_FragCoord.xy,vec2(12.9898,78.233)))*43758.5453);
    color=vec4(c+(grain-.5)/255.,1.);
}
)";

} // namespace temple::shaders
