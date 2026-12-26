#pragma once

namespace temple::shaders {

inline const char* kSiteVert = R"(
#version 330 core
layout(location=0) in vec3 position;
layout(location=1) in vec3 normal;
layout(location=2) in float material;
uniform mat4 vp;
out vec3 p;
flat out vec3 n;
flat out int m;
void main(){
    p=position;
    n=normal;
    m=int(material);
    gl_Position=vp*vec4(p,1.);
}
)";

inline const char* kSiteFrag = R"(
#version 330 core
in vec3 p;
flat in vec3 n;
flat in int m;
uniform vec3 eye;
uniform int site;
uniform int count;
uniform vec4 posts[128];
uniform sampler2D ground;  // Lepakshi: sun past the roofs, open sky, sun past the pillars
uniform vec4 groundMap;    // Scale and offset from metres to texture
uniform float roofed;
out vec4 color;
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

float hash(vec2 p){
    vec3 a=fract(vec3(p.xyx)*vec3(.1031,.1030,.0973));
    a+=dot(a,a.yzx+33.33);
    return fract((a.x+a.y)*a.z);
}
float noise(vec2 p){
    vec2 i=floor(p),f=fract(p);
    f=f*f*(3.-2.*f);
    return mix(mix(hash(i),hash(i+vec2(1,0)),f.x),
               mix(hash(i+vec2(0,1)),hash(i+1.),f.x),f.y);
}
float line(float d,float w){
    float aa=max(.0001,fwidth(d)*.62);
    return 1.-smoothstep(w-aa,w+aa,abs(d));
}
float seam(vec2 uv) {
    vec2 q=.5-abs(fract(uv)-.5);
    return min(q.x,q.y);
}
float masonry(vec2 uv){
    uv.x+=.5*mod(floor(uv.y),2.);
    return (.84+.28*hash(floor(uv)))*(1.-.52*line(seam(uv),.016));
}
float shadow(vec2 q){
    float v=1.;
    for(int i=0;i<count;++i) {
        vec4 a=posts[i];
        vec2 d=q-a.xy;
        float r=a.z, len=a.w;
        vec2 shaft=vec2(.65,-.95)*len;
        float t=clamp(dot(d,shaft)/dot(shaft,shaft),0.,1.);
        vec2 s=d-t*shaft;
        float contact=smoothstep(.72,6.,dot(d,d)/(r*r));
        float sun=smoothstep(.62,1.5+3.5*t,dot(s,s)/(r*r));
        v=min(v,(.55+.45*contact)*(.59+.41*sun));
    }
    return v;
}
bool ground5(vec3 N) { return N.y>.62 && p.y<.3; }
void main() {
    vec3 ray=normalize(p-eye);
    vec3 N=dot(n,ray)>0.?-n:n;
    float dist=length(p-eye);
    vec3 sun=normalize(vec3(-.65,1.,.95));
    vec3 haze=vec3(.89,.84,.72);
    if(m==0){
        float h=clamp(ray.y,0.,1.);
        vec2 sky=ray.xz/(h+.09);
        float cloud=.61*noise(sky*2.)+.26*noise(sky*6.)+.13*noise(sky*19.);
        vec3 c=mix(haze,vec3(.15,.43,.66),sqrt(h)*1.13);
        c=mix(c,vec3(.99,.96,.91),.74*smoothstep(.5,.8,cloud)*smoothstep(0.,.16,h));
        c+=vec3(.94,.73,.46)*pow(max(0.,dot(ray,sun)),28.);
        color=vec4(c,1.);
        return;
    }
    vec2 uv=abs(N.y)>.62?p.xz:vec2(abs(N.x)>abs(N.z)?p.z:p.x,p.y);
    float grit=.52*noise(uv*1.6)+.25*noise(uv*9.)+.16*noise(uv*48.)+.07*noise(uv*213.);
    float light=max(0.,dot(N,sun));
    vec3 c=vec3(.36,.29,.21);
    bool floorStone=(m==1 || m==2 || m==13);
    if(m==1 || m==19){
        float grass=.44*noise(uv*.2)+.32*noise(uv*1.2)+.24*noise(uv*50.);
        c=mix(vec3(.18,.26,.13),vec3(.75,.68,.32),grass);
        if(m==19) c*=vec3(.49,.69,.63);
        if(site==5 && m==1) c=mix(vec3(.50,.36,.22),vec3(.44,.42,.22),grass)*(.8+.4*noise(uv*.05));
        if(site==3 && m==1){
            float d=length(p.xz);
            float path=exp(-.51*pow(abs(d-12.8),2.))+.55*exp(-.42*abs(p.z))*step(0.,p.x);
            c=mix(c,vec3(.64,.53,.34),min(.68,path)*noise(uv*.85));
        }
    } else if(m==2){
        c=(site==1?vec3(.44,.367,.28):site==5?vec3(.60,.53,.45):vec3(.70,.61,.45))*masonry(uv/vec2(1.48,1.03));
        if(site==5) {
            // Rings of petals mark the dance floor.
            vec2 q=p.xz-vec2(0.,-8.);
            float a=atan(q.y,q.x),d=length(q);
            float band=line(d-2.5,.045)+line(d-2.33,.02)+line(d-1.55-.42*abs(cos(8.*a)),.02)+line(d-.62-.2*cos(8.*a),.016);
            c+=vec3(.26,.12,.05)*band;
            // From high above, the stones step back so that the pillars stand out.
            c=mix(c,vec3(.34,.29,.24),.8*smoothstep(25.,80.,eye.y));
        }
        if(site==1) {
            vec2 q=vec2(p.x+8.,abs(p.z)-9.);
            float a=atan(q.y,q.x),d=length(q);
            float band=line(d-2.6,.044)+line(d-2.42,.022)+line(d-1.42-.41*cos(12.*a),.015);
            c+=vec3(.43,.29,.13)*band;
            c*=.77+.30*smoothstep(1.,5.,abs(p.z)-9.)+.6*smoothstep(-4.,5.,p.x);
        }
    } else if(m==3 || m==4 || m==6 || m==7){
        c=site==0?vec3(.232,.212,.186):site==5?vec3(.55,.49,.42):vec3(.28,.225,.165);
        if(m==3) c*=masonry(uv/1.65);
        if(m==4 && site==5){
            // Two rows of lotus petals
            vec2 g=uv/vec2(.20,.16);
            g.x+=.5*mod(floor(g.y),2.);
            vec2 f=fract(g)-vec2(.5,0.);
            float petal=abs(f.x)-.44*sqrt(max(0.,1.-f.y*f.y));
            float close=1.-smoothstep(.12,.5,max(fwidth(g.x),fwidth(g.y)));
            c*=1.+close*(.12*(1.-smoothstep(-.1,-.02,petal))-.34*(1.-smoothstep(0.,.07,abs(petal))));
        } else if(m==4 && abs(N.y)<.62){
            float carving=cos(uv.y*41.)+.75*cos(uv.x*23.+sin(uv.y*27.));
            // Fade out before the pattern gets finer than the pixels.
            c*=.87+.28*carving*(1.-smoothstep(.6,2.2,max(fwidth(uv.y)*41.,fwidth(uv.x)*32.)));
        } else if(m==4 && site==0 && p.y>4.6 && dot(p.xz,p.xz)<4.) {
            c*=.78+.52*pow(abs(cos(16.*atan(p.z,p.x))),.6);
        }
        if(m==6){
            vec2 q=site==0?p.xz:site==5?p.xz-vec2(0.,-8.):vec2(p.x+8.,abs(p.z)-9.);
            float a=atan(q.y,q.x),d=length(q);
            c+=vec3(.38,.244,.09)*pow(abs(cos(a*8.+sin(4.*d))),4.);
            if(site==0) c+=vec3(.20,.13,.05)*pow(abs(cos(a*16.-3.*d)),9.)*smoothstep(.2,1.,d);
        }
        if(m==7){
            vec2 v=abs(fract(uv*2.7)-.5);
            float cut=abs(v.x+v.y-.28);
            if(cut<.13 && p.y>1. && p.y<4.2) discard;
            c*=.83+.3*cos(cut*46.);
        }
    } else if(m==5) {
        float groove=cos(uv.y*93.)*(1.-smoothstep(.7,2.4,fwidth(uv.y)*93.))*step(abs(N.y),.62);
        c=(site==0?vec3(.52,.37,.18):vec3(.66,.42,.15))*(.9+.24*groove);
        if(site==0 && p.y>4.6 && abs(N.y)>.62) c*=.72+.42*abs(cos(20.*atan(p.z,p.x)));
        c+=vec3(.62,.43,.19)*pow(max(0.,dot(reflect(ray,N),sun)),7.);
    } else if(m==8 || m==9){
        c=(m==8?vec3(.82,.737,.58):vec3(.65,.55,.429))*masonry(uv/vec2(.89,.38));
        if(site==5) c=(m==8?vec3(.63,.56,.48):vec3(.55,.49,.42))*masonry(uv/vec2(1.35,.62));
        if(site==2 && m==9 && abs(N.y)<.2) {
            c*=.77;
            vec2 q=abs(p.xz-vec2(45.65,0));
            if(min(q.x,q.y)<3.81 && p.y<24.) {
                float course=fract(p.y*91./24.);
                c*=.67+.42*smoothstep(.15,.83,course);
            }
        }
        c*=.85+.17*smoothstep(0.,2.,p.y);
    } else if(m==10) {
        c=vec3(.052,.043,.037);
        if(site==5 && p.x<-20.) c+=vec3(.10,.095,.09)*max(0.,dot(N,sun))+vec3(.5)*pow(max(0.,dot(reflect(ray,N),sun)),24.);
        // One flame lights the shrine of Belur.
        if(site==0 && p.x<-11.) c+=vec3(1.5,.74,.25)*exp(-1.5*dot(p.zy-vec2(0.,.95),p.zy-vec2(0.,.95)));
    } else if(m==11 || m==12) {
        c=(m==11 ? vec3(.547,.51,.444) : vec3(.351,.38,.385));
        c*=.5+grit;
        c+=vec3(.16,.18,.07)*smoothstep(.59,.75,noise(uv*3.)*.45+grit*.55);
    } else if(m==13){
        vec2 q=abs(fract(uv/vec2(1.48,.91))-.5);
        float stripe=line(q.x-.468,.017)+line(q.x-.421,.005);
        float petal=line(length(q)-.162-.033*cos(8.*atan(q.x,q.y)),.009);
        c=vec3(.53,.104,.105)+vec3(.35,.25,.13)*(stripe+petal*.48);
        c*=.72+.35*smoothstep(-.4,.4,cos(p.z*.73+p.x*.33))+.23*noise(uv*.2);
    } else if(m==14 || m==15 || m==20) {
        if(m==20) {
            vec2 d=vec2(p.x-10.8*clamp(round(p.x/10.8),-2.,2.),abs(p.z)-22.05);
            if(length(d)<5.33 || (abs(p.z)<13.25 && length(vec2(max(0.,abs(p.x)-13.25),p.z))<13.25)) discard;
        }
        c=m==15?vec3(.52,.202,.152):vec3(.88,.81,.706);
        if(abs(N.y)<.1) c*=.88+.12*masonry(uv/vec2(1.4,.55));
    } else if(m==16){
        vec2 tile=fract(uv*3.1)-.5;
        float d=length(tile);
        float bars=line(d-.373,.036)+line(abs(tile.x)+abs(tile.y)-.54,.035);
        c=mix(vec3(1.37,1.21,.95),mix(vec3(.27,.494,.56),vec3(.66,.202,.123),step(.5,hash(floor(uv*3.1)))),min(1.,bars));
    } else if(m==17){
        vec2 q=p.xz;
        if(p.y<39.) {
            if(abs(p.z)>15.) q-=vec2(round(p.x/10.8)*10.8,sign(p.z)*22.05);
            else q.x-=sign(p.x)*13.25;
        }
        float a=atan(q.y,q.x), d=length(q)/(abs(p.z)>15.?5.4:13.25);
        float b=d+.037*cos(24.*a);
        float motif=line(b-.6,.026)+line(b-.31,.018)+line(d-.86,.022)+line(d-.94,.016);
        c=mix(vec3(.86,.76,.60),vec3(.184,.316,.376),clamp(motif,0.,1.));
        if(d<.19 || d>.968) c=vec3(.46,.19,.132);
        c+=vec3(.18,.145,.09)*cos(32.*a)*cos(49.*d);
    } else if(m==21) {
        float glint=pow(max(0.,dot(N,normalize(sun-ray))),17.);
        c=vec3(.195,.175,.16)*(.75+.5*grit)+vec3(.21,.17,.13)*glint;
        if(site==5) c=vec3(.56,.49,.42)*(.7+.6*grit);
    } else if(m==23) {
        // Ceiling paintings: panels between borders of cloth patterns
        vec2 bay=abs(fract(p.xz/vec2(2.9,5.8))-.5)*vec2(2.9,5.8);
        vec2 room2=vec2(1.45,2.9)-bay;
        float e=min(room2.x,room2.y), along=room2.x<room2.y?p.z:p.x;
        vec2 id=floor(p.xz/vec2(2.9,5.8));
        vec3 red=vec3(.50,.155,.085), ochre=vec3(.74,.50,.20), cream=vec3(.86,.77,.58), black=vec3(.10,.085,.08), green=vec3(.20,.31,.22);
        c=mix(red,ochre,step(.6,hash(id)));
        vec2 q=fract(p.xz/.58)-.5;
        float dots=1.-smoothstep(.1,.13,length(q));
        float petals=line(length(q)-.25-.05*cos(8.*atan(q.y,q.x)),.022);
        c=mix(c,cream,max(petals*.75,dots)*smoothstep(.52,.6,e));
        // A lotus in the middle of every panel
        vec2 l=(fract(p.xz/vec2(2.9,5.8))-.5)*vec2(2.9,5.8);
        float r=length(l), rose=.62+.1*cos(12.*atan(l.y,l.x));
        c=mix(c,r<rose-.05?mix(cream,green,step(.34+.05*cos(12.*atan(l.y,l.x)),r)):black,1.-smoothstep(rose-.02,rose,r));
        if(e<.52) {
            float w=fract(along/.24)-.5;
            c=e<.12?black:e<.17?cream:e<.36?mix(red,cream,step(abs(w)*.36,.10-abs(e-.265))):e<.41?cream:e<.47?green:black;
        }
        c*=.72+.42*noise(uv*2.3); // Five centuries of smoke and damp
    } else if(m==18) {
        c=vec3(2.6,1.72,.78);
    } else if(m==22) {
        // Morning beyond the east door
        c=mix(vec3(1.35,1.02,.62),vec3(1.05,1.1,1.12),smoothstep(.3,3.2,p.y));
        c*=.82+.25*noise(uv*1.7);
    }
    if(m!=16 && m!=18 && m!=22) {
        c*=.68+.62*grit;
        if(site==5) {
            vec4 day=texture(ground,(p.xz+N.xz*.35)*groundMap.xy+groundMap.zw);
            float direct=texture(ground,(p.xz+N.xz*.1+vec2(.65,-.95)*max(0.,p.y))*groundMap.xy+groundMap.zw).r;
            if(ground5(N)) { direct=day.r*day.b; day.g*=day.a; }
            bool outside=max(abs(p.x)-47.,abs(p.z)-53.)>0. || p.y>4.35;
            if(outside) day=vec4(1.);
            if(outside || m==21 || m==10) direct=1.; // The serpent throws a shadow but stands in the sun
            float open=mix(1.-.35*(1.-day.g),day.g,roofed);
            if(N.y<-.5) open*=.86; // Light from the floor
            direct=mix(1.-.3*(1.-direct),direct,roofed);
            c*=mix(vec3(.62,.54,.44),vec3(.54,.56,.62),day.g)*open+vec3(.075,.056,.04)+vec3(.80,.68,.50)*light*direct;
        } else c*=site==4?vec3(.74,.72,.69)+light*.36:vec3(.54,.56,.63)+vec3(.64,.565,.44)*light;
        if(site==0) c*=vec3(.86,.78,.70);
        if(site==0 && p.y>4.7 && dot(p.xz,p.xz)<4.) c*=mix(vec3(1.25,1.2,1.1),vec3(1.95,1.85,1.7),smoothstep(4.8,6.5,p.y));
        c+=c*lampLight(p,N)*(site==2 || site==3 ? 1.2 : 2.4);
        if(floorStone && site!=5 && dist<115.) c*=mix(shadow(p.xz),1.,smoothstep(20.,57.,eye.y)*.65);
    }
    float fog=site==0?(eye.y>4.8?0.:.027):site==1?.019:site==4?.003:.005;
    if(eye.y>12.) fog*=.21;
    if(site==1) haze=vec3(.67,.52,.33);
    if(site==0) haze=vec3(.49,.365,.238);
    if(m==18 || m==22) fog*=.2;
    color=vec4(mix(c,haze,1.-exp(-dist*fog)),1.);
}
)";
} // namespace temple::shaders
