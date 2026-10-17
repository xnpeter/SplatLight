#include "bake.h"
#include "project.h"
#include <QCoreApplication>
#include <QTemporaryDir>
#include <cmath>
#include <cstdio>
#include <stdexcept>

using namespace sl;
using namespace sl::experiment;
namespace {
void check(bool ok,const char *message) {if(!ok)throw std::runtime_error(message);}
void near(double a,double b,double tolerance,const char *message) {check(std::abs(a-b)<=tolerance,message);}
Coefficients fixture() {
    Coefficients a{};
    for(int ch=0;ch<3;ch++) {
        a[0][ch]=(.35+.13*ch-.5)/.28209479177387814;
        for(int k=1;k<16;k++)a[k][ch]=.025*std::sin(k*2.13+ch*.91);
    }
    return a;
}
void fitting() {
    const auto z=basis({0,0,1});
    near(z[0],.28209479177387814,1e-14,"DC constant");
    near(z[2],.4886025119029199,1e-14,"Z first order sign");
    near(z[6],.6307831305050401,1e-14,"Z second order");
    near(z[12],.7463526651802308,1e-14,"Z third order");
    near(basis({1,0,0})[3],-.4886025119029199,1e-14,"X sign matches INRIA");
    auto a=fixture();Fitter fitter(128);Document doc;
    auto same=fitter.fit(a,doc,{1});
    check(same==a,"neutral grade preserves all coefficient bits");
    auto negative=a;negative[0][0]=-4;
    check(fitter.fit(negative,doc,{1},true)==negative,"nonnegative neutral preview does not refit a clipped SH function");
    for(int k=0;k<16;k++)for(int ch=0;ch<3;ch++)near(same[k][ch],a[k][ch],3e-7,"identity roundtrip");
    doc.nodes[0].exposure=1;doc.nodes[0].offset.master=.04;
    auto b=fitter.fit(a,doc,{.6f});
    // mix=.6: effective affine transform is 1.6*c + .024.
    for(int k=0;k<16;k++)for(int ch=0;ch<3;ch++) {
        const double expected=1.6*a[k][ch]+(k==0?(.3+.024)/.28209479177387814:0);
        near(b[k][ch],expected,8e-7,"affine fit transforms all bands and DC bias");
    }
    doc.nodes[0].gamma.master=.8;
    b=fitter.fit(a,doc,{.6f});Error e;
    for(const auto &y:directions(521,.817))e.add(color(b,y),apply(color(a,y),doc,{.6f}));
    check(e.rmse()>1e-7 && e.rmse()<.01,"nonlinear fit is approximate with held-out validation");
    doc.bypass=true;
    const auto unchanged=fitter.fit(a,doc,weights(doc,{},0));
    check(unchanged==a,"bypass preserves original coefficients exactly");
    doc.bypass=false;doc.nodes[0].saturation=0;doc.nodes[0].gamma.master=0;
    b=fitter.fit(a,doc,{1});
    for(const auto &y:directions(65,.231)) {
        const auto c=color(b,y);near(c.x(),c.y(),1e-6,"saturation matrix mixes channels");
        near(c.y(),c.z(),1e-6,"saturation matrix mixes channels");
    }
}
void windows() {
    Document doc;auto &n=doc.nodes[0];n.exposure=1;n.window.enabled=true;
    n.window.radius={1,1,1};n.window.feather=.25;
    n.setWindowKey(0);n.window.center={1,0,0};n.setWindowKey(1);
    Trajectory p;p.dynamic=true;p.sigma=2;p.opacity=.9;p.position={.875,0,0};p.velocity={1,0,0};
    check(constantWindowWeights(doc,p,0,1),"co-moving feather membership is constant");
    near(weights(doc,p,0)[0],.5,1e-6,"fractional feather weight");
    near(weights(doc,p,1)[0],.5,1e-6,"fractional feather weight remains constant");
    const auto a=fixture();const auto b=Fitter(128).fit(a,doc,weights(doc,p,.5));
    for(int i=0;i<20;i++)for(const auto &y:directions(32,.1))
        near((color(b,y)-apply(color(a,y),doc,weights(doc,p,i/19.f))).length(),0,2e-6,"tracked fixed grade bakes over time");
    p.velocity={};
    check(!constantWindowWeights(doc,p,0,1),"sweeping Window is not invariant despite static exposure");
    check(std::abs(weights(doc,p,0)[0]-weights(doc,p,1)[0])>.1,"sweep actually changes membership");
    // A narrow excursion between endpoint samples must not be called constant.
    n.windowKeys.clear();n.window.center={-2,0,0};n.setWindowKey(0);
    n.window.center={.875,0,0};n.setWindowKey(.015f);
    n.window.center={-2,0,0};n.setWindowKey(.03f);
    check(!constantWindowWeights(doc,p,0,.03f),"subframe crossing is rejected by interval certificate");
    n.windowKeys.clear();n.window.center={};n.window.feather=0;
    p.position={1,0,0};p.velocity={-2,0,0};
    check(!constantWindowWeights(doc,p,0,1),"hard-edge chord with identical endpoint weights is not invariant");
    p.position={0,0,0};p.velocity={.1,0,0};
    for(auto shape:{WindowShape::Ellipsoid,WindowShape::Box,WindowShape::Cylinder}) {
        n.window.shape=shape;check(constantWindowWeights(doc,p,0,1),"convex core certificate supports all shapes");
        p.position={10,0,0};check(constantWindowWeights(doc,p,0,1),"conservative exterior certificate");p.position={};
    }
    n.window.feather=.25;n.setWindowKey(0);n.window.radius={.2,.2,.2};n.setWindowKey(1);
    check(!constantWindowWeights(doc,p,0,1),"scale-changing windows conservatively uncertified");
    n.enabled=false;check(constantWindowWeights(doc,p,0,1),"disabled node doesn't block bake");
}
void trackerAndSave() {
    Scene scene;scene.dynamic=true;scene.duration=2;
    for(int i=0;i<125;i++) {
        Splat s{};
        s.posTime[0]=(i%5-2)*.04f;s.posTime[1]=((i/5)%5-2)*.04f;s.posTime[2]=(i/25-2)*.04f;
        s.motionSigma[0]=.2;s.motionSigma[1]=-.1;s.motionSigma[2]=.05;s.motionSigma[3]=100;s.scaleOpacity[3]=.8;
        scene.splats.push_back(s);
    }
    Document doc;doc.nodes[0].window.enabled=true;doc.nodes[0].window.radius={.5,.5,.5};doc.nodes[0].gamma.master=.3;
    const auto tracked=trackWindow(scene,doc.nodes[0],0,2,30);
    check(tracked.completed && tracked.keys.size()==61,"existing tracker yields complete translation keys");
    doc.nodes[0].windowKeys=tracked.keys;
    QTemporaryDir temp;Project project;project.assetPath=temp.path()+"/source.ply";project.document=doc;
    const auto path=temp.path()+"/tracked.splatlight";
    ProjectCodec::save(path,project);const auto loaded=ProjectCodec::load(path);
    check(loaded.document.json()==doc.json(),"existing project stores fixed grade and animated Window exactly");
    for(const auto &s:scene.splats) {
        Trajectory p;p.dynamic=true;p.position={s.posTime[0],s.posTime[1],s.posTime[2]};p.velocity={.2,-.1,.05};
        check(constantWindowWeights(loaded.document,p,0,2),"actual tracker output permits fixed membership bake for moving core");
    }
}
void lifetimes() {
    Document doc;auto &n=doc.nodes[0];n.exposure=1;n.window.enabled=true;
    n.window.center={};n.window.radius={1,1,1};n.setWindowKey(0);n.setWindowKey(.4);
    n.window.center={2,0,0};n.setWindowKey(1);n.setWindowKey(2);
    Trajectory a;a.dynamic=true;a.opacity=.9;a.sigma=.02;a.centerTime=.2;a.position={};
    auto b=a;b.centerTime=1.2;b.position={2,0,0};
    for(const auto &p:{a,b}) {
        check(!constantWindowWeights(doc,p,0,2),"whole-clip check rejects handoff primitives");
        const auto active=visibleInterval(p,0,2,.01);
        check(active.has_value(),"handoff primitive has visible lifetime");
        check(constantWindowWeights(doc,p,active->start,active->end),"each handoff primitive is constant during its own life");
        near(p.alpha((active->start+active->end)*.5f),.9,1e-6,"effective lifetime centered at Gaussian peak");
        near(p.alpha(active->start),.01,3e-6,"analytic threshold boundary");
    }
    auto invisible=a;invisible.centerTime=5;
    check(!visibleInterval(invisible,0,2,.01),"no overlap with requested clip");
    invisible=a;invisible.opacity=.005;
    check(!visibleInterval(invisible,0,2,.01),"low peak stays below cutoff");
    // Narrow birth: duration sampling is local to the lifetime, not clip frames.
    a.sigma=.00001;a.centerTime=.12345;
    const auto tiny=visibleInterval(a,0,2,.01);
    check(tiny && temporalSamples(doc,a,*tiny,64).size()>=64,"short-lived primitive cannot fall between audit frames");

    // A sweep genuinely crosses a visible lifetime. Its mean is a better constant
    // target than peak selection, but cannot eliminate the temporal residual.
    n.windowKeys.clear();n.window.center={};n.setWindowKey(0);n.window.center={2,0,0};n.setWindowKey(1);
    a.position={.875,0,0};a.centerTime=.5;a.sigma=.25;
    const auto active=visibleInterval(a,0,1,.01);
    check(!constantWindowWeights(doc,a,active->start,active->end),"visible crossing is still not exactly bakeable");
    const auto fit=temporalSamples(doc,a,*active,128), audit=temporalSamples(doc,a,*active,513,true);
    const QVector3D input(.3,.4,.5);
    const auto mean=averageTarget(input,doc,fit),peak=apply(input,doc,weights(doc,a,.5));
    WeightedError meanError,peakError;
    for(const auto &s:audit){auto target=apply(input,doc,s.nodeWeights);meanError.add(mean,target,s);peakError.add(peak,target,s);}
    check(meanError.rmse()>1e-3 && meanError.rmse()<peakError.rmse(),"lifetime mean reduces but does not remove temporal error");
    const auto dense=averageTarget(input,doc,temporalSamples(doc,a,*active,1024),false);
    near((dense-mean).length(),0,1e-4,"time quadrature converges");

    // Nonlinear serial nodes must average final colors, not each node's weights.
    Document chain;chain.nodes[0].exposure=1;Node second;second.gamma.master=1;chain.nodes.push_back(second);
    const std::vector<TemporalSample> states{{0,1,1,{0,0}},{1,1,1,{1,1}}};
    const QVector3D c(.25,.25,.25);
    const auto target=averageTarget(c,chain,states);
    near(target.x(),(.25+std::sqrt(.5))*.5,1e-6,"average final nonlinear pipeline outputs");
    check((target-apply(c,chain,{.5,.5})).length()>.01,"averaged masks are not equivalent");
    Coefficients coefficients{};for(int ch=0;ch<3;ch++)coefficients[0][ch]=(.25-.5)/.28209479177387814;
    const auto baked=Fitter(64).fitLifetime(coefficients,chain,states);
    for(const auto &y:directions(31,.4))near((color(baked,y)-target).length(),0,2e-6,"lifetime SH fit preserves mean final color");
}
}
int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    try {fitting();windows();trackerAndSave();lifetimes();std::puts("SH3 fit, Window invariance, tracker, save/load, lifetime handoff and weighted fit: passed");return 0;}
    catch(const std::exception &e){std::fprintf(stderr,"%s\n",e.what());return 1;}
}
