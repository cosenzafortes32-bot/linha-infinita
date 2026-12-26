#include <jni.h>
#include <string>
#include <sstream>
#include <cstdint>
#include <cstring>
#include <cmath>
#include <vector>
#include <array>
#include <limits>

namespace Off {
    constexpr size_t BALL_SPIN        = 0x08;
    constexpr size_t BALL_POSITION    = 0x20;
    constexpr size_t BALL_VELOCITY    = 0x30;
    constexpr size_t BALL_RADIUS      = 0x50;
    constexpr size_t BALL_NUMBER      = 0x7C;
    constexpr size_t BALL_IS_ON_TABLE = 0x80;
    constexpr size_t BALL_SIZE        = 0x88;
}

struct Vec2 { float x, y; };
static inline Vec2  v2add(Vec2 a, Vec2 b){ return {a.x+b.x, a.y+b.y}; }
static inline Vec2  v2sub(Vec2 a, Vec2 b){ return {a.x-b.x, a.y-b.y}; }
static inline Vec2  v2mul(Vec2 a, float s){ return {a.x*s, a.y*s}; }
static inline float v2dot(Vec2 a, Vec2 b){ return a.x*b.x + a.y*b.y; }
static inline float v2len(Vec2 a){ return std::sqrt(a.x*a.x + a.y*a.y); }
static inline Vec2  v2norm(Vec2 a){ float l=v2len(a); return l>1e-9f ? Vec2{a.x/l,a.y/l} : Vec2{0,0}; }

struct BallView {
    std::array<uint8_t, Off::BALL_SIZE> raw{};
    template<typename T> T read(size_t o) const { T v{}; std::memcpy(&v, raw.data()+o, sizeof(T)); return v; }
    template<typename T> void write(size_t o, const T& v){ std::memcpy(raw.data()+o, &v, sizeof(T)); }
    Vec2  getPosition() const { return read<Vec2>(Off::BALL_POSITION); }
    void  setPosition(Vec2 v){ write(Off::BALL_POSITION, v); }
    float getRadius()   const { return read<float>(Off::BALL_RADIUS); }
    void  setRadius(float v) { write(Off::BALL_RADIUS, v); }
    int   getNumber()   const { return read<int>(Off::BALL_NUMBER); }
    void  setNumber(int v)   { write(Off::BALL_NUMBER, v); }
    bool  getIsOnTable()const { return read<uint8_t>(Off::BALL_IS_ON_TABLE) != 0; }
    void  setIsOnTable(bool v){ uint8_t b=v?1:0; write(Off::BALL_IS_ON_TABLE, b); }
};

struct TableInfo { float width=254.f, height=127.f, pocketRadius=8.f; };

static constexpr float INF = std::numeric_limits<float>::infinity();
struct AABBHit { float t; int axis; };

static AABBHit rayExitAABB(Vec2 o, Vec2 d, float mnx, float mxx, float mny, float mxy){
    float tx=INF, ty=INF;
    if (d.x> 1e-9f) tx=(mxx-o.x)/d.x; else if (d.x<-1e-9f) tx=(mnx-o.x)/d.x;
    if (d.y> 1e-9f) ty=(mxy-o.y)/d.y; else if (d.y<-1e-9f) ty=(mny-o.y)/d.y;
    if (tx<0.f) tx=INF; if (ty<0.f) ty=INF;
    return tx<=ty ? AABBHit{tx,0} : AABBHit{ty,1};
}

static float rayCircle(Vec2 o, Vec2 d, Vec2 c, float r){
    Vec2 oc = v2sub(o,c);
    float a = v2dot(d,d);
    if (a < 1e-12f) return INF;
    float b = 2.f*v2dot(oc,d);
    float cc = v2dot(oc,oc) - r*r;
    float disc = b*b - 4.f*a*cc;
    if (disc < 0.f) return INF;
    float s = std::sqrt(disc);
    float t1 = (-b - s)/(2.f*a), t2 = (-b + s)/(2.f*a);
    if (t1 > 1e-6f) return t1;
    if (t2 > 1e-6f) return t2;
    return INF;
}

static void TraceInfiniteLine(std::ostringstream& out, Vec2 cuePos, Vec2 aimDir,
    const TableInfo& table, const std::vector<BallView>& balls,
    int maxBounces, float maxLength, bool stopAtFirstBall)
{
    Vec2 origin = cuePos, dir = v2norm(aimDir);
    const float R = 3.800475f;
    float minX = -table.width*0.5f + R, maxX = table.width*0.5f - R;
    float minY = -table.height*0.5f + R, maxY = table.height*0.5f - R;
    float total = 0.f; int bounces = 0;

    out << "=== LINHA INFINITA (debug) ===\n";
    out << "Origem: (" << origin.x << ", " << origin.y << ") | Direcao: ("
        << dir.x << ", " << dir.y << ") | paraNa1aBola=" << (int)stopAtFirstBall << "\n";

    while (bounces < maxBounces && total < maxLength) {
        AABBHit wall = rayExitAABB(origin, dir, minX, maxX, minY, maxY);
        float bestT = INF; int bestIdx = -1;
        for (size_t i=0; i<balls.size(); ++i) {
            if (!balls[i].getIsOnTable() || balls[i].getNumber()==0) continue;
            float t = rayCircle(origin, dir, balls[i].getPosition(), R + balls[i].getRadius());
            if (t < bestT) { bestT = t; bestIdx = (int)i; }
        }
        if (bestIdx >= 0 && bestT < wall.t) {
            Vec2 hit = v2add(origin, v2mul(dir, bestT));
            out << "[t=" << total+bestT << "] BOLA #" << balls[bestIdx].getNumber()
                << " @ (" << hit.x << ", " << hit.y << ")\n";
            total += bestT; origin = v2add(hit, v2mul(dir, 0.01f));
            if (stopAtFirstBall){ out << "=== FIM (parou na primeira bola) ===\n"; return; }
            continue;
        }
        if (wall.t == INF) break;
        Vec2 hit = v2add(origin, v2mul(dir, wall.t));
        out << "[t=" << total+wall.t << "] PAREDE @ (" << hit.x << ", " << hit.y
            << ") eixo=" << (wall.axis==0 ? 'X' : 'Y') << "\n";
        if (wall.axis==0) dir.x = -dir.x; else dir.y = -dir.y;
        total += wall.t; origin = v2add(hit, v2mul(dir, 0.01f)); bounces++;
    }
    out << "=== FIM (bounces=" << bounces << ", comprimento=" << total << ") ===\n";
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_example_linhainfinita_MainActivity_runTrace(JNIEnv* env, jobject /*this*/) {
    TableInfo table;
    BallView cue, eight, one;
    cue.setNumber(0);   cue.setRadius(3.800475f);   cue.setPosition({-80.f, 0.f});   cue.setIsOnTable(true);
    eight.setNumber(8); eight.setRadius(3.800475f); eight.setPosition({60.f, 10.f}); eight.setIsOnTable(true);
    one.setNumber(1);   one.setRadius(3.800475f);   one.setPosition({90.f, -30.f}); one.setIsOnTable(true);
    std::vector<BallView> balls = {cue, eight, one};
    Vec2 aim = v2sub(eight.getPosition(), cue.getPosition());
    std::ostringstream out;
    TraceInfiniteLine(out, cue.getPosition(), aim, table, balls, 6, 2000.f, false);
    out << "\n";
    TraceInfiniteLine(out, cue.getPosition(), aim, table, balls, 6, 2000.f, true);
    return env->NewStringUTF(out.str().c_str());
}
