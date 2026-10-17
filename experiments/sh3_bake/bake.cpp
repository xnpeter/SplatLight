#include "bake.h"
#include <QQuaternion>
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace sl::experiment {
Basis basis(QVector3D d) {
    d.normalize();
    const double x=d.x(), y=d.y(), z=d.z(), xx=x*x, yy=y*y, zz=z*z;
    return {0.28209479177387814,
        -0.4886025119029199*y, 0.4886025119029199*z, -0.4886025119029199*x,
        1.0925484305920792*x*y, -1.0925484305920792*y*z,
        0.31539156525252005*(2*zz-xx-yy), -1.0925484305920792*x*z,
        0.5462742152960396*(xx-yy), -0.5900435899266435*y*(3*xx-yy),
        2.890611442640554*x*y*z, -0.4570457994644658*y*(4*zz-xx-yy),
        0.3731763325901154*z*(2*zz-3*xx-3*yy),
        -0.4570457994644658*x*(4*zz-xx-yy), 1.445305721320277*z*(xx-yy),
        -0.5900435899266435*x*(xx-3*yy)};
}
QVector3D color(const Coefficients &a,const Basis &y,bool nonnegative) {
    QVector3D result;
    for(int ch=0;ch<3;ch++) {
        double v=.5;
        for(int k=0;k<16;k++)v+=a[k][ch]*y[k];
        result[ch]=float(nonnegative?std::max(0.,v):v);
    }
    return result;
}
std::vector<Basis> directions(int count,double phase) {
    if(count<16 || count>8192)throw std::runtime_error("Direction count must be 16..8192.");
    std::vector<Basis> result;
    for(int i=0;i<count;i++) {
        const double z=1-2*(i+.5)/count, r=std::sqrt(std::max(0.,1-z*z));
        const double a=i*2.399963229728653+phase;
        result.push_back(basis({float(r*std::cos(a)),float(r*std::sin(a)),float(z)}));
    }
    return result;
}
QVector3D Trajectory::at(float time) const {
    return dynamic?position+velocity*(time-centerTime):position;
}
double Trajectory::alpha(float time) const {
    if(!dynamic)return opacity;
    const double dt=(time-centerTime)/double(sigma);
    return opacity*std::exp(-.5*dt*dt);
}
std::vector<float> weights(const Document &doc,const Trajectory &p,float time) {
    std::vector<float> result;
    for(const auto &node:doc.nodes)
        result.push_back(!doc.bypass && node.enabled?node.mix*node.windowWeight(time,p.at(time)):0);
    return result;
}
QVector3D apply(QVector3D c,const Document &doc,const std::vector<float> &w) {
    if(w.size()!=doc.nodes.size())throw std::runtime_error("Node/weight count mismatch.");
    for(size_t i=0;i<w.size();i++)if(w[i]>0)c=c*(1-w[i])+grade(c,doc.nodes[i])*w[i];
    return c;
}
namespace {
bool neutral(const Node &n) {
    const auto zero=[](const Wheel &w){return w.x==0 && w.y==0 && w.master==0;};
    return zero(n.lift)&&zero(n.gamma)&&zero(n.gain)&&zero(n.offset)&&n.exposure==0&&
        n.contrast==1&&n.saturation==1&&n.temperature==0&&n.tint==0&&n.colorBoost==0&&
        n.shadows==0&&n.highlights==0&&n.hue==0&&(!n.cst || !n.cst->enabled);
}
// The renderer interpolates translation linearly and holds keys outside their range.
// Fixed rotation/radius makes q(t) affine. Each supported shape's distance is a
// convex, 1-Lipschitz norm, so core and conservative exterior certificates follow.
bool constantSlot(const Window &a,const Window &b,QVector3D pa,QVector3D pb) {
    if(a.radius!=b.radius || a.rotation!=b.rotation)return false;
    const auto qa=a.worldToLocal().map(pa), qb=b.worldToLocal().map(pb);
    // A tiny numerical tolerance is necessary after float32 animation transforms.
    // It is stated in the report; this isn't a proof in exact rational arithmetic.
    const float width=std::max(.0001f,a.feather+a.featherOut);
    if(1.5f*(qa-qb).length()/width<=1e-6f)return true;
    const float da=a.normalizedDistance(qa), db=a.normalizedDistance(qb);
    if(std::max(da,db)<=1+a.featherOut-width)return true;
    return a.normalizedDistance((qa+qb)*.5f)-(qb-qa).length()*.5f>=1+a.featherOut;
}
}
bool constantWindowWeights(const Document &doc,const Trajectory &p,float start,float end) {
    if(!std::isfinite(start)||!std::isfinite(end)||end<start)return false;
    if(doc.bypass)return true;
    for(const auto &n:doc.nodes) {
        if(!n.enabled||n.mix<=0||!n.hasEnabledWindow())continue;
        std::vector<float> times{start,end};
        for(int slot=0;slot<n.windowCount();slot++) {
            const auto &keys=slot?n.extraWindows[slot-1].keys:n.windowKeys;
            for(const auto &k:keys)if(k.time>start && k.time<end)times.push_back(k.time);
        }
        std::sort(times.begin(),times.end());
        times.erase(std::unique(times.begin(),times.end()),times.end());
        const float reference=n.windowWeight(start,p.at(start));
        for(size_t i=1;i<times.size();i++) {
            const float t0=times[i-1], t1=times[i];
            for(int slot=0;slot<n.windowCount();slot++) {
                auto a=n.windowAt(t0,slot), b=n.windowAt(t1,slot);
                if(!a.enabled)continue;
                if(!constantSlot(a,b,p.at(t0),p.at(t1)))return false;
            }
            if(std::abs(n.windowWeight(t1,p.at(t1))-reference)>1e-6f)return false;
        }
    }
    return true;
}
std::optional<Interval> visibleInterval(const Trajectory &p,float start,float end,double threshold) {
    if(!(threshold>0 && threshold<=1) || !std::isfinite(start)||!std::isfinite(end)||end<start)
        throw std::runtime_error("Invalid visibility interval/threshold.");
    if(p.opacity<threshold)return std::nullopt;
    if(!p.dynamic)return Interval{start,end};
    if(!(p.sigma>0) || !std::isfinite(p.sigma))throw std::runtime_error("Invalid temporal sigma.");
    const double half=p.sigma*std::sqrt(2*std::log(double(p.opacity)/threshold));
    const double lo=std::max(double(start),p.centerTime-half),hi=std::min(double(end),p.centerTime+half);
    if(hi<lo)return std::nullopt;
    // Outward rounding keeps the sufficient certificate conservative at boundaries.
    return Interval{std::max(start,std::nextafter(float(lo),-INFINITY)),
                    std::min(end,std::nextafter(float(hi),INFINITY))};
}
std::vector<TemporalSample> temporalSamples(const Document &doc,const Trajectory &p,Interval interval,int count,bool validation) {
    if(count<1 || count>10001 || interval.end<interval.start)throw std::runtime_error("Invalid temporal quadrature.");
    if(interval.end==interval.start)return {};
    std::vector<double> cuts{interval.start,interval.end};
    for(const auto &n:doc.nodes)if(n.enabled && n.mix>0 && n.hasEnabledWindow())
        for(int slot=0;slot<n.windowCount();slot++) {
            const auto &keys=slot?n.extraWindows[slot-1].keys:n.windowKeys;
            for(const auto &k:keys)if(k.time>interval.start&&k.time<interval.end)cuts.push_back(k.time);
        }
    std::sort(cuts.begin(),cuts.end());cuts.erase(std::unique(cuts.begin(),cuts.end()),cuts.end());
    const double step=(double(interval.end)-interval.start)/count;
    std::vector<TemporalSample> result;
    for(size_t i=1;i<cuts.size();i++) {
        const int n=std::max(1,int(std::ceil((cuts[i]-cuts[i-1])/step)));
        const double dt=(cuts[i]-cuts[i-1])/n;
        for(int j=0;j<n;j++) {
            const int points=validation?2:1;
            for(int k=0;k<points;k++) {
                const double u=validation?(k?.7886751345948129:.2113248654051871):.5;
                const float t=cuts[i-1]+(j+u)*dt;
                result.push_back({t,dt/points,p.alpha(t),weights(doc,p,t)});
            }
        }
    }
    return result;
}
QVector3D averageTarget(QVector3D c,const Document &doc,const std::vector<TemporalSample> &samples,bool nonnegative) {
    double sum=0;std::array<double,3> value{};
    for(const auto &s:samples) {
        const double w=s.measure();if(w<=0)continue;
        const auto target=apply(c,doc,s.nodeWeights);sum+=w;
        for(int ch=0;ch<3;ch++)value[ch]+=w*(nonnegative?std::max(0.f,target[ch]):target[ch]);
    }
    if(sum==0)return c;
    return {float(value[0]/sum),float(value[1]/sum),float(value[2]/sum)};
}
Fitter::Fitter(int count):samples_(directions(count)) {
    // Reorthogonalized modified Gram-Schmidt: precompute R^-1 Q^T once.
    // No normal equations, per-Gaussian optimizer, or neural training.
    std::array<std::vector<double>,16> q;
    std::array<std::array<double,16>,16> r{};
    for(int k=0;k<16;k++) {
        q[k].resize(count);
        for(int i=0;i<count;i++)q[k][i]=samples_[i][k];
        for(int pass=0;pass<2;pass++)for(int j=0;j<k;j++) {
            double dot=0;
            for(int i=0;i<count;i++)dot+=q[j][i]*q[k][i];
            r[j][k]+=dot;
            for(int i=0;i<count;i++)q[k][i]-=dot*q[j][i];
        }
        double norm=0;for(double v:q[k])norm+=v*v;
        r[k][k]=std::sqrt(norm);
        if(r[k][k]<1e-10)throw std::runtime_error("Rank-deficient SH sampling.");
        for(double &v:q[k])v/=r[k][k];
    }
    for(int k=15;k>=0;k--) {
        inverse_[k]=q[k];
        for(int j=k+1;j<16;j++)for(int i=0;i<count;i++)inverse_[k][i]-=r[k][j]*inverse_[j][i];
        for(double &v:inverse_[k])v/=r[k][k];
    }
}
Coefficients Fitter::fit(const Coefficients &source,const Document &doc,const std::vector<float> &w,bool nonnegative) const {
    return fitLifetime(source,doc,{{0,1,1,w}},nonnegative);
}
Coefficients Fitter::fitLifetime(const Coefficients &source,const Document &doc,const std::vector<TemporalSample> &states,bool nonnegative) const {
    if(states.empty())return source;
    bool active=false;
    bool identity=true;
    for(const auto &s:states) {
        if(s.nodeWeights.size()!=doc.nodes.size())throw std::runtime_error("Node/weight count mismatch.");
        if(s.measure()<=0)continue;
        for(size_t i=0;i<s.nodeWeights.size();i++) {
            active|=s.nodeWeights[i]>0;
            identity&=s.nodeWeights[i]<=0 || neutral(doc.nodes[i]);
        }
    }
    if(!active)return source;
    // All normalized real SH basis functions through degree 3 have |Y| < .75.
    // Preserve neutral edits exactly unless the desktop working-range clamp may act.
    for(int ch=0;ch<3;ch++) {
        double bound=.5;for(const auto &v:source)bound+=.75*std::abs(v[ch]);
        identity&=bound<=60000;
    }
    if(identity)return source;
    Coefficients result{};
    for(size_t i=0;i<samples_.size();i++) {
        auto c=averageTarget(color(source,samples_[i],nonnegative),doc,states,nonnegative);
        for(int ch=0;ch<3;ch++) {
            if(!std::isfinite(c[ch]))throw std::runtime_error("Non-finite grade output.");
            const double v=(nonnegative?std::max(0.f,c[ch]):c[ch])-.5;
            for(int k=0;k<16;k++)result[k][ch]+=inverse_[k][i]*v;
        }
    }
    // PLY stores float32; measure errors after that conversion, not double precision.
    for(auto &coefficient:result)for(auto &v:coefficient)v=float(v);
    return result;
}
void Error::add(QVector3D actual,QVector3D target) {
    for(int ch=0;ch<3;ch++) {
        const double e=std::abs(double(actual[ch])-target[ch]);
        if(!std::isfinite(e))throw std::runtime_error("Non-finite validation error.");
        squared+=e*e;maximum=std::max(maximum,e);channels++;
    }
}
double Error::rmse() const {return channels?std::sqrt(squared/channels):0;}
void WeightedError::add(QVector3D actual,QVector3D target,const TemporalSample &s) {
    for(int ch=0;ch<3;ch++) {
        const double e=double(actual[ch])-target[ch];
        if(!std::isfinite(e))throw std::runtime_error("Non-finite weighted error.");
        squared+=s.measure()*e*e;mass+=s.measure();
        maxPremultiplied=std::max(maxPremultiplied,s.alpha*std::abs(e));
    }
}
double WeightedError::rmse() const {return mass?std::sqrt(squared/mass):0;}
}
