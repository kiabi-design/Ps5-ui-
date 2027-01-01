// Detailed frames: every one is a pile of flat parts (metal, stone, glowing lines and the window
// for the picture) painted one over another. Included by shapes.h.
#pragma once
namespace ornate {
const float PI=3.14159265f;
struct Metal{uint32_t dark,light,glow;float rough=0;};
const Metal STEEL={0x3d4659,0xeef3fa,0x58bdf5},GOLD={0x6b4a1c,0xffeaa8,0xffc94d},BRONZE={0x4a2b1c,0xe8a878,0xff8a4a},
 NIGHT={0x141a2a,0x4a5878,0x58bdf5},ICE={0x2a6a9c,0xe8fbff,0x8fe8ff},FIRE={0xb02a10,0xffd060,0xff7a20},LEAF={0x8a6a20,0xffe9a0,0xffd860},
 PURPLE={0x3a2468,0xc8b0ff,0xb070ff},PINK={0x9c2a5c,0xffd0e4,0xff70a8},RED={0x5a1420,0xf06070,0xff4058},CYAN={0x0a4a5a,0x70f0ff,0x30f0ff};
struct Layer{Outline o;Metal m;int kind;}; // 0 metal, 1 glow, 2 picture
typedef std::vector<Layer> Icon;
static Point polar(float r,float t,float cx=0,float cy=0){return {cx+r*cosf(t*2*PI),cy+r*sinf(t*2*PI)};}
static Outline ngon(int n,float r,float turn=-.25f,float cx=0,float cy=0){Outline o;for(int i=0;i<n;i++)o.push_back(polar(r,turn+i/(float)n,cx,cy));return o;}
static Outline circ(float r,float cx=0,float cy=0){return ngon(64,r,0,cx,cy);}
static Outline star(int n,float a,float b,float turn=-.25f){Outline o;for(int i=0;i<2*n;i++)o.push_back(polar(i&1?b:a,turn+i/(2.f*n)));return o;}
static Outline arc(float r0,float r1,float t0,float t1){Outline o;for(int i=0;i<=16;i++)o.push_back(polar(r1,t0+(t1-t0)*i/16));for(int i=16;i>=0;i--)o.push_back(polar(r0,t0+(t1-t0)*i/16));return o;}
// pointed leaf / feather / blade from a to b
static Outline leaf(Point a,Point b,float w){Outline o;float dx=b.x-a.x,dy=b.y-a.y,l=hypotf(dx,dy),nx=-dy/l,ny=dx/l;
 for(int s=1;s>=-1;s-=2)for(int i=0;i<10;i++){float t=s>0?i/10.f:1-i/10.f,k=sinf(PI*powf(t,.8f))*w*s;o.push_back({a.x+dx*t+nx*k,a.y+dy*t+ny*k});}return o;}
static Outline mirror(Outline o){for(auto&p:o)p.x=-p.x;return o;}
static void both(Icon&c,const Outline&o,Metal m,int k=0){c.push_back({o,m,k});c.push_back({mirror(o),m,k});}
static void window(Icon&c,const Outline&o,Metal frame,float out=1.09f){Outline big=o,mid=o;for(auto&p:big)p.x*=out,p.y*=out;for(auto&p:mid)p.x*=1.035f,p.y*=1.035f;
 c.push_back({big,frame,0});c.push_back({mid,frame,1});c.push_back({o,frame,2});}
// thick line through points
static void line(Icon&c,const std::vector<Point>&p,float w,Metal m,int kind){
 for(size_t i=0;i+1<p.size();i++){float dx=p[i+1].x-p[i].x,dy=p[i+1].y-p[i].y,l=hypotf(dx,dy),nx=-dy/l*w,ny=dx/l*w,ex=dx/l*w*.7f,ey=dy/l*w*.7f;
  c.push_back({{{p[i].x+nx-ex,p[i].y+ny-ey},{p[i+1].x+nx+ex,p[i+1].y+ny+ey},{p[i+1].x-nx+ex,p[i+1].y-ny+ey},{p[i].x-nx-ex,p[i].y-ny-ey}},m,kind});}}
static void mline(Icon&c,std::vector<Point>p,float w,Metal m,int kind){line(c,p,w,m,kind);for(auto&q:p)q.x=-q.x;line(c,p,w,m,kind);}
static Outline sym(std::vector<Point> right){Outline o=right;for(int i=(int)right.size()-1;i>=0;i--)if(right[i].x>0.001f)o.push_back({-right[i].x,right[i].y});return o;}
static Outline scaled(Outline o,float s,float dy=0){for(auto&p:o)p.x*=s,p.y=p.y*s+dy;return o;}
static void figure(Icon&c,const Outline&o,Metal m,float grow=1.07f){c.push_back({scaled(o,grow),m,0});c.push_back({scaled(o,(grow+1)/2),m,1});c.push_back({o,m,4});}
const Metal IRON={0x14161c,0x8a93a6,0xff6a30},BONE={0x6a5c48,0xf4ead2,0xffb060},WOOD={0x3a2012,0xa8703c,0xffa040},DARK={0x05070c,0x222a3c,0x58bdf5};
const Metal STONE={0x34353a,0xb4b2aa,0x60e0ff,.45f},BASALT={0x0e0c0e,0x5c5458,0xff5a10,.6f},SAND={0x6a4c28,0xe8cc90,0xffc040,.35f},
 OAK={0x2c180c,0x9c6434,0xffa040,.4f},RUST={0x3c1c10,0xa8623a,0xff8030,.55f},MOSS={0x1c2c10,0x7ca040,0xa0ff60,.6f},BLACK={0x08090c,0x565c6c,0xff3040,.12f},
 SILVER={0x55606e,0xffffff,0x80d0ff},BRASS={0x5a3c10,0xf4d070,0xffc040,.1f},EMER={0x04402c,0x50f0a0,0x40ffb0},SAPH={0x0c1c6c,0x60a0ff,0x50b0ff},
 RUBY={0x50040c,0xff5060,0xff3050},AMBER={0x7a3c00,0xffd040,0xffb000},AMETH={0x2c0c50,0xc080ff,0xb060ff},LEATHER={0x2a1408,0x8a5430,0xffa040,.3f},
 IVORY={0x7a6c58,0xfff6e0,0xffc080,.15f},RUBBER={0x050506,0x34363c,0xff3030,.2f},VERM={0x5a0c08,0xe84830,0xff6040,.15f};
typedef std::vector<Point> Path;
static void add(Icon&c,const Outline&o,Metal m,int kind=0){c.push_back({o,m,kind});}
static void dot(Icon&c,float x,float y,float r,Metal m,int kind=0){add(c,circ(r,x,y),m,kind);}
static void rivet(Icon&c,float x,float y,float r,Metal m){dot(c,x,y,r*1.5f,BLACK);dot(c,x,y,r,m);}
static void gem(Icon&c,float x,float y,float r,Metal m,Metal set=BRASS){add(c,ngon(8,r*1.45f,.0625f,x,y),set);add(c,ngon(6,r,0,x,y),m);add(c,ngon(3,r*.35f,-.25f,x-r*.2f,y-r*.2f),SILVER);}
static Outline rect(float x0,float y0,float x1,float y1,float r=.03f){return rounded({{x0,y0},{x1,y0},{x1,y1},{x0,y1}},r);}
static Path curve(Point a,Point b,Point d,int n=14){Path p;for(int i=0;i<=n;i++){float t=i/(float)n,q=1-t;p.push_back({q*q*a.x+2*q*t*b.x+t*t*d.x,q*q*a.y+2*q*t*b.y+t*t*d.y});}return p;}
static Path ring(float r,float t0,float t1,int n=40){Path p;for(int i=0;i<=n;i++)p.push_back(polar(r,t0+(t1-t0)*i/n));return p;}
// a body that gets thinner along the path: horns, snakes, claws, branches
static void taper(Icon&c,const Path&p,float w0,float w1,Metal m,bool two=false){Outline l,r;int n=p.size();for(int i=0;i<n;i++){Point a=p[std::max(i-1,0)],b=p[std::min(i+1,n-1)];float dx=b.x-a.x,dy=b.y-a.y,len=hypotf(dx,dy),w=w0+(w1-w0)*i/(n-1.f);
  l.push_back({p[i].x-dy/len*w,p[i].y+dx/len*w});r.push_back({p[i].x+dy/len*w,p[i].y-dx/len*w});}
 l.insert(l.end(),r.rbegin(),r.rend());add(c,l,m);if(two)add(c,mirror(l),m);}
static void frame(Icon&c,const Outline&o,Metal m,float out=1.09f){window(c,o,m,out);}
static Icon make(int k){Icon c;
 switch(k){
 case 0:{for(int i=0;i<9;i++){float t=i/9.f;add(c,rounded({polar(.7f,t-.052f),polar(i%2?.97f:1.02f,t-.045f),polar(i%3?1.0f:.95f,t+.048f),polar(.7f,t+.052f)},.04f),STONE);
   Point p=polar(.845f,t);Path g;if(i%3==0)g={{p.x-.05f,p.y+.07f},{p.x,p.y-.08f},{p.x+.05f,p.y+.07f}};else if(i%3==1)g={{p.x,p.y-.08f},{p.x,p.y+.08f},{p.x+.06f,p.y},{p.x,p.y-.02f}};else g={{p.x-.05f,p.y-.07f},{p.x+.05f,p.y},{p.x-.05f,p.y+.07f}};line(c,g,.012f,STONE,1);}
  frame(c,circ(.65f),STONE,1.1f);break;}
 case 1:{for(float s:{-1.f,1.f}){Point a={-.82f*s,.2f},b={.82f*s,.96f};line(c,{a,b},.07f,IVORY,0);for(Point p:{a,b}){dot(c,p.x-.05f,p.y+.04f*s,.085f,IVORY);dot(c,p.x+.05f,p.y-.05f*s,.085f,IVORY);}}
  frame(c,rounded({{-.68f,-.46f},{.68f,-.46f},{.68f,.5f},{.3f,.82f},{-.3f,.82f},{-.68f,.5f}},.2f),BLACK,1.1f);
  add(c,circ(.27f,0,-.7f),IVORY);add(c,rect(-.15f,-.58f,.15f,-.36f,.06f),IVORY);for(float x:{-.11f,.11f}){dot(c,x,-.69f,.075f,BLACK);dot(c,x,-.69f,.028f,RUBY,1);}add(c,{{0,-.62f},{.04f,-.54f},{-.04f,-.54f}},BLACK);for(float x:{-.07f,0.f,.07f})line(c,{{x,-.45f},{x,-.37f}},.008f,BLACK,0);break;}
 case 2:{for(int i=0;i<10;i++)line(c,{polar(.6f,i/10.f),polar(1.03f,i/10.f)},.014f,SILVER,0);for(float r:{.76f,.9f})for(int i=0;i<10;i++)line(c,curve(polar(r,i/10.f),polar(r*.86f,(i+.5f)/10),polar(r,(i+1)/10.f),8),.009f,SILVER,0);
  frame(c,circ(.62f),BLACK,1.08f);
  for(float a:{-.55f,-.2f,.2f,.55f}){taper(c,curve({.07f,-.72f},{.3f+fabsf(a)*.2f,-.9f+a*.3f},{.36f,-.56f+a*.45f}),.026f,.01f,BLACK,true);}
  add(c,circ(.14f,0,-.66f),BLACK);add(c,circ(.085f,0,-.82f),BLACK);add(c,{{-.04f,-.71f},{.04f,-.71f},{0,-.66f},{.04f,-.6f},{-.04f,-.6f},{0,-.66f}},RUBY,1);break;}
 case 3:{const float r[13]={1.0f,.9f,.97f,.86f,1.02f,.92f,.99f,.88f,1.03f,.9f,.96f,.87f,1.0f};Outline o;for(int i=0;i<13;i++)o.push_back(polar(r[i],i/13.f));add(c,o,BASALT);
  for(int i=0;i<9;i++){float t=i/9.f+.02f;Path p={polar(.66f,t),polar(.76f,t+.035f),polar(.83f,t-.01f),polar(.96f,t+.03f)};line(c,p,.016f,BASALT,1);line(c,{p[1],polar(.86f,t+.075f)},.008f,BASALT,1);}
  frame(c,circ(.62f),BASALT,1.1f);break;}
 case 4:{add(c,circ(1),RUBBER);for(int i=0;i<28;i++){float t=i/28.f;line(c,{polar(.88f,t),polar(.99f,t+.022f)},.018f,BLACK,0);}line(c,ring(.85f,0,1,64),.008f,VERM,0);
  add(c,circ(.79f),SILVER);add(c,circ(.73f),BLACK);for(int i=0;i<5;i++){float t=i/5.f-.25f;for(float s:{-.022f,.022f})taper(c,{polar(.55f,t+s),polar(.75f,t+s*1.3f)},.03f,.022f,SILVER);}
  add(c,arc(.6f,.72f,.9f,1.04f),VERM);frame(c,circ(.6f),STEEL,1.07f);for(int i=0;i<5;i++){Point p=polar(.66f,i/5.f-.15f);rivet(c,p.x,p.y,.02f,SILVER);}break;}
 case 5:{const float t[13]={.75f,.82f,.68f,.89f,.61f,.96f,.54f,.03f,.47f,.1f,.4f,.17f,.33f};const float l[13]={1.06f,.98f,.98f,.92f,.92f,.9f,.9f,.86f,.86f,.8f,.8f,.74f,.74f};
  for(int i=12;i>=0;i--){Point a=polar(.4f,t[i]),b=polar(l[i],t[i]);add(c,leaf(a,b,.065f),i%3?STEEL:IRON);line(c,{a,polar(l[i]-.12f,t[i])},.006f,BLACK,0);line(c,{polar(.7f,t[i]-.05f),polar(.7f,t[i]+.05f)},.02f,BRASS,0);}
  add(c,rect(-.86f,.66f,.86f,.98f,.08f),IRON);for(int i=0;i<7;i++)rivet(c,-.72f+i*.24f,.89f,.024f,SILVER);frame(c,rounded({{-.56f,-.34f},{0,-.62f},{.56f,-.34f},{.56f,.7f},{-.56f,.7f}},.08f),IRON,1.09f);gem(c,0,-.66f,.09f,RUBY,IRON);break;}
 case 6:{line(c,{{.9f,.96f},{-.5f,-.6f}},.075f,OAK,0);for(int i=0;i<6;i++){float u=i*.055f;line(c,{{.93f-1.4f*u,.87f-1.56f*u},{.82f-1.4f*u,.97f-1.56f*u}},.02f,LEATHER,0);}
  add(c,rounded({{-1.04f,-.56f},{-.62f,-.98f},{-.44f,-.82f},{-.22f,-.94f},{-.04f,-.74f},{-.72f,-.08f},{-.9f,-.26f},{-.82f,-.44f}},.04f),STEEL);line(c,{{-.86f,-.4f},{-.38f,-.86f}},.025f,BRASS,0);
  frame(c,rounded({{-.5f,-.62f},{.62f,-.62f},{.8f,-.4f},{.8f,.52f},{.62f,.72f},{-.5f,.72f},{-.68f,.52f},{-.68f,-.4f}},.06f),BASALT,1.11f);
  const float e[7][2]={{-.86f,.3f},{-.78f,.62f},{-.6f,.88f},{.3f,-.86f},{.62f,-.9f},{.92f,-.66f},{-.3f,.92f}};for(auto&q:e){float n=hypotf(q[0]+.1f,q[1]);add(c,leaf({q[0],q[1]},{q[0]+(q[0]+.1f)/n*.17f,q[1]+q[1]/n*.17f},.03f),AMBER,1);dot(c,q[0],q[1],.022f,AMBER,1);}break;}
 }return c;}

// the same Stamp as the simple shapes have; all sizes below are given for a 440 pixel picture
static void paint(Stamp &s, int shape) {
    const int n = s.n;
    const float unit = n / 440.f, half = n / 2.f, sc = half - 9 * unit;
    const size_t all = (size_t)n * n;
    // R G B: the frame, already multiplied by its share; P: share of the picture; A: of both
    std::vector<float> R(all), G(all), B(all), P(all), A(all), d(all);
    auto noise = [](float x, float y) {
        auto h = [](int i, int j) {
            unsigned v = i * 374761393u + j * 668265263u;
            v = (v ^ (v >> 13)) * 1274126177u;
            return ((v ^ (v >> 16)) & 255) / 255.f;
        };
        const int a = (int)x, b = (int)y;
        const float u = x - a, w = y - b;
        return (h(a, b) * (1 - u) + h(a + 1, b) * u) * (1 - w) + (h(a, b + 1) * (1 - u) + h(a + 1, b + 1) * u) * w;
    };
    const Icon icon = make(shape);
    for (const Layer &L : icon) {
        const Outline &o = L.o;
        const int count = o.size();
        float x0 = 9, x1 = -9, y0 = 9, y1 = -9;
        for (auto &p : o) x0 = fminf(x0, p.x), x1 = fmaxf(x1, p.x), y0 = fminf(y0, p.y), y1 = fmaxf(y1, p.y);
        auto pixel = [&](float v) { return std::max(0, std::min(n - 1, (int)(v * sc + half))); };
        const int i0 = pixel(x0 - .1f), i1 = pixel(x1 + .1f), j0 = pixel(y0 - .1f), j1 = pixel(y1 + .1f);
        for (int j = std::max(0, j0 - 1); j <= std::min(n - 1, j1 + 1); j++) // distance to the part, negative inside
            for (int i = std::max(0, i0 - 1); i <= std::min(n - 1, i1 + 1); i++) {
                if (i < i0 || i > i1 || j < j0 || j > j1) { d[(size_t)j * n + i] = 99; continue; }
                const float px = (i + .5f - half) / sc, py = (j + .5f - half) / sc;
                float best = 1e9f;
                bool inside = false;
                for (int q = 0; q < count; q++) {
                    const Point a = o[q], b = o[(q + 1) % count];
                    const float dx = b.x - a.x, dy = b.y - a.y, len = dx * dx + dy * dy;
                    const float t = len > 0 ? clamp01(((px - a.x) * dx + (py - a.y) * dy) / len) : 0;
                    const float ex = px - a.x - t * dx, ey = py - a.y - t * dy;
                    best = fminf(best, ex * ex + ey * ey);
                    if ((a.y > py) != (b.y > py) && px < a.x + (py - a.y) / (b.y - a.y) * (b.x - a.x)) inside = !inside;
                }
                d[(size_t)j * n + i] = (inside ? -1 : 1) * sqrtf(best) * sc;
            }
        for (int j = j0; j <= j1; j++)
            for (int i = i0; i <= i1; i++) {
                const size_t at = (size_t)j * n + i;
                const float cov = clamp01(.5f - d[at]), far = d[at] / unit;
                if (L.kind == 0 && cov < 1 && far < 9) { // soft shadow on what is under the part
                    const float k = 1 - .35f * (1 - clamp01(far / 9));
                    R[at] *= k, G[at] *= k, B[at] *= k, P[at] *= k;
                }
                if (L.kind == 1 && far < 14 && cov < 1) { // light around a glowing line
                    const float t = 1 - clamp01(far / 14), k = .45f * t * t * A[at];
                    const uint32_t q = L.m.glow;
                    R[at] += ((q >> 16 & 255) * A[at] - R[at]) * k / (A[at] > 0 ? A[at] : 1);
                    G[at] += ((q >> 8 & 255) * A[at] - G[at]) * k / (A[at] > 0 ? A[at] : 1);
                    B[at] += ((q & 255) * A[at] - B[at]) * k / (A[at] > 0 ? A[at] : 1);
                    P[at] *= 1 - k;
                }
                if (cov <= 0) continue;
                const float keep = 1 - cov;
                R[at] *= keep, G[at] *= keep, B[at] *= keep, P[at] *= keep, A[at] += cov * (1 - A[at]);
                if (L.kind == 2) { P[at] += cov; continue; }
                uint32_t col = L.m.glow;
                if (L.kind == 0) { // lit from the upper left, with a dark edge
                    const float gx = d[(size_t)j * n + std::min(i + 1, n - 1)] - d[(size_t)j * n + std::max(i - 1, 0)];
                    const float gy = d[(size_t)std::min(j + 1, n - 1) * n + i] - d[(size_t)std::max(j - 1, 0) * n + i];
                    const float len = hypotf(gx, gy), f = len > 0 ? (-gx - gy * 1.6f) / len / 1.89f : 0;
                    const float bevel = 1 - clamp01(-far / 11);
                    col = blend(L.m.dark, L.m.light, .55f + f * .45f * bevel - (j / (float)n - .5f) * .45f);
                    col = blend(col, 0x0c101a, clamp01((far + 3) / 3) * .6f);
                    if (L.m.rough > 0) {
                        const float x = i / unit, y = j / unit;
                        const float m = 1 + L.m.rough * (noise(x / 14, y / 14) + noise(x / 4, y / 4) * .6f - .8f);
                        auto lit = [&](int c) { return (uint32_t)std::min(255.f, std::max(0.f, c * m)); };
                        col = lit(col >> 16 & 255) << 16 | lit(col >> 8 & 255) << 8 | lit(col & 255);
                    }
                }
                R[at] += (col >> 16 & 255) * cov, G[at] += (col >> 8 & 255) * cov, B[at] += (col & 255) * cov;
            }
    }
    for (size_t at = 0; at < all; at++) {
        if (A[at] <= 0) continue;
        const float art = clamp01(P[at] / A[at]), metal = A[at] - P[at];
        auto channel = [&](float v) { return (uint32_t)std::min(255.f, metal > .001f ? v / metal : 0.f); };
        s.cover[at] = (uint8_t)(clamp01(A[at]) * 255 + .5f), s.art[at] = (uint8_t)(art * 255 + .5f);
        s.frame[at] = channel(R[at]) << 16 | channel(G[at]) << 8 | channel(B[at]);
    }
}
} // namespace ornate
