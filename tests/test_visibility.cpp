#include "../src/visibility.h"
#include "../src/model.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <limits>
#include <random>
#include <stdexcept>
#include <string>

namespace {
int assertions=0;
void check(bool condition,const char *message) {
    ++assertions;
    if (!condition) throw std::runtime_error(message);
}
float halfWidth(const sl::Splat &s) {
    return s.scaleOpacity[3]>.01f?s.motionSigma[3]*std::sqrt(2*std::log(s.scaleOpacity[3]/.01f)):0;
}
std::vector<uint32_t> reference(const sl::Scene &scene,float time) {
    std::vector<uint32_t> ids;
    for (size_t i=0;i<scene.splats.size();++i) {
        const auto &s=scene.splats[i]; const float width=halfWidth(s),dt=time-s.posTime[3];
        if (!(width==0 || std::abs(dt)>width)) ids.push_back(uint32_t(i));
    }
    return ids;
}
void parity(sl::TemporalVisibilityIndex &index,const sl::Scene &scene,float time) {
    check(index.candidates(time)==reference(scene,time),"candidate IDs differ from the original float predicate");
}
sl::Splat splat(float center,float sigma,float opacity) {
    sl::Splat s{};s.posTime[3]=center;s.motionSigma[3]=sigma;s.scaleOpacity[3]=opacity;return s;
}
sl::Scene randomScene(size_t count) {
    sl::Scene scene;scene.dynamic=true;
    std::mt19937 rng(831271);
    std::uniform_real_distribution<float> center(-30,90),sigma(.0001f,.1f),opacity(0,1);
    scene.splats.reserve(count);
    for (size_t i=0;i<count;++i) scene.splats.push_back(splat(center(rng),sigma(rng),opacity(rng)));
    return scene;
}
void tests() {
    sl::TemporalVisibilityIndex index;
    sl::Scene empty;index.build(empty);parity(index,empty,0);
    check(index.stats().sourceCount==0,"empty build resets source count");
    auto scene=randomScene(30000);index.build(scene);
    std::mt19937 rng(593);
    std::uniform_real_distribution<float> times(-50,110);
    for (int i=0;i<400;++i) parity(index,scene,times(rng));
    parity(index,scene,20);
    check(index.stats().intervalTests<scene.splats.size()/20,"sparse query must avoid scanning the scene");
    const auto last=index.candidates(20);
    check(index.stats().cacheHit && index.stats().intervalTests==0,"camera-only queries reuse temporal candidates");
    check(last==reference(scene,20),"cached candidate order remains source order");
    for (size_t i=0;i<scene.splats.size();i+=103) {
        const auto &s=scene.splats[i];const float width=halfWidth(s);
        for (float boundary:{s.posTime[3]-width,s.posTime[3]+width}) {
            parity(index,scene,boundary);
            parity(index,scene,std::nextafter(boundary,-std::numeric_limits<float>::infinity()));
            parity(index,scene,std::nextafter(boundary,std::numeric_limits<float>::infinity()));
        }
    }
    sl::Scene edges;
    const float inf=std::numeric_limits<float>::infinity(),nan=std::numeric_limits<float>::quiet_NaN();
    for (float center:{0.f,1e-30f,-1e-30f,1e20f,-1e20f,inf,nan})
        for (float sigma:{0.f,1e-30f,.02f,1e30f,-1.f,inf,nan})
            for (float opacity:{0.f,.01f,std::nextafter(.01f,1.f),1.f})
                edges.splats.push_back(splat(center,sigma,opacity));
    index.build(edges);
    for (float t:{-inf,-1e30f,-1e20f,-1.f,0.f,1e-30f,1.f,1e20f,1e30f,inf,nan}) parity(index,edges,t);
    // Same source size with changed intervals must invalidate the cached time.
    scene.splats[0]=splat(200,.01f,1);index.build(scene);parity(index,scene,200);
    scene.splats[0]=splat(0,.01f,1);index.build(scene);parity(index,scene,200);
    sl::Scene staticScene;
    for (int i=0;i<5000;++i) staticScene.splats.push_back(splat(0,1e6f,i%13?1.f:0.f));
    index.build(staticScene);
    for (float t:{0.f,10.f,-10.f,1e7f,0.f}) parity(index,staticScene,t);
    check(index.stats().candidateCount==reference(staticScene,0).size(),"static visibility count");
    index.build(empty);parity(index,empty,0);
    check(index.stats().indexedCount==0,"rebuild clears prior interval tree");
}
void benchmark(bool dense) {
    auto scene=randomScene(1000000);
    if (dense) for (auto &s:scene.splats) {s.posTime[3]=0;s.motionSigma[3]=1e6f;}
    sl::TemporalVisibilityIndex index;
    using Clock=std::chrono::steady_clock;
    const auto start=Clock::now();index.build(scene);
    const double buildMs=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
    // Match the old viewport: precompute widths once, then scan 80-byte splats.
    std::vector<float> widths;for (const auto &s:scene.splats) widths.push_back(halfWidth(s));
    std::vector<uint32_t> ids;
    size_t originalTotal=0,indexedTotal=0;
    constexpr int queries=120;
    auto before=Clock::now();
    for (int q=0;q<queries;++q) {
        const float time=float((q*37)%queries)*.5f;ids.clear();
        for (size_t i=0;i<scene.splats.size();++i) {
            const float dt=time-scene.splats[i].posTime[3];
            if (!(widths[i]==0 || std::abs(dt)>widths[i])) ids.push_back(uint32_t(i));
        }
        originalTotal+=ids.size();
    }
    const double originalMs=std::chrono::duration<double,std::milli>(Clock::now()-before).count()/queries;
    before=Clock::now();
    for (int q=0;q<queries;++q) indexedTotal+=index.candidates(float((q*37)%queries)*.5f).size();
    const double indexedMs=std::chrono::duration<double,std::milli>(Clock::now()-before).count()/queries;
    check(originalTotal==indexedTotal,"benchmark candidate totals match");
    std::cout<<(dense?"dense/static":"sparse/dynamic")<<" 1,000,000 splats: build "<<buildMs
        <<" ms; full scan "<<originalMs<<" ms/query; index "<<indexedMs<<" ms/query; memory "
        <<index.stats().memoryBytes/(1024.*1024.)<<" MiB; last interval tests "<<index.stats().intervalTests<<'\n';
}
}
int main(int argc,char **argv) {
    try {
        tests();
        if (argc>1 && std::string(argv[1])=="--benchmark") {benchmark(false);benchmark(true);}
        std::cout<<assertions<<" temporal visibility checks passed\n";
        return 0;
    } catch (const std::exception &e) {std::cerr<<e.what()<<'\n';return 1;}
}
