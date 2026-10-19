#include "shbake.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>
namespace sl::sh {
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
Projection::Projection(int count):samples_(directions(count)) {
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
Coefficients Projection::fit(const std::function<QVector3D(const Basis &)> &target) const {
    Coefficients result{};
    for(size_t i=0;i<samples_.size();i++) {
        const auto c=target(samples_[i]);
        for(int ch=0;ch<3;ch++) {
            if(!std::isfinite(c[ch]))throw std::runtime_error("Non-finite SH bake target.");
            for(int k=0;k<16;k++)result[k][ch]+=inverse_[k][i]*(double(c[ch])-.5);
        }
    }
    for(auto &a:result)for(auto &v:a)v=float(v);
    return result;
}
namespace {
bool neutralPrimary(const Node &n) {
    auto zero=[](const Wheel &w){return w.x==0&&w.y==0&&w.master==0;};
    return zero(n.lift)&&zero(n.gamma)&&zero(n.gain)&&zero(n.offset)&&n.exposure==0&&
        n.contrast==1&&n.saturation==1&&n.temperature==0&&n.tint==0&&n.colorBoost==0&&
        n.shadows==0&&n.highlights==0&&n.hue==0;
}
bool bounded(const Coefficients &a) {
    // Addition theorem: each normalized real SH basis through l=3 is < .75.
    // Conservative for every direction, including unsampled extrema.
    for(int c=0;c<3;c++) {
        double bound=std::abs(.5+a[0][c]*.28209479177387814);
        for(int k=1;k<16;k++)bound+=.75*std::abs(a[k][c]);
        if(!std::isfinite(bound)||bound>59999)return false;
    }
    return true;
}
Coefficients matrixTransform(const Coefficients &a,const QMatrix3x3 &m) {
    Coefficients out{};
    constexpr double c0=.28209479177387814;
    for(int k=0;k<16;k++)for(int r=0;r<3;r++) {
        for(int c=0;c<3;c++)out[k][r]+=double(m(r,c))*(a[k][c]+(k==0?.5/c0:0));
        if(k==0)out[k][r]-=.5/c0;
    }
    return out;
}
}
Baker::Baker(const Document &doc) {
    if(!canBake(doc))throw std::runtime_error("PLY baking requires global nodes; save Windows in the project.");
    if(doc.bypass)return;
    for(const auto &node:doc.nodes) {
        if(!node.enabled||node.mix<=0)continue;
        Stage s; s.primary=node;s.primary.cst.reset();s.neutral=neutralPrimary(node);
        s.matrix.setToIdentity();
        if(node.cst&&node.cst->enabled) {
            s.matrix=colorTransformMatrix(*node.cst);
            if(node.cst->inputGamut!=node.cst->outputGamut||node.cst->inputTransfer!=node.cst->outputTransfer)
                s.cst=node.cst;
        }
        linear_ &= s.neutral && (!s.cst || (s.cst->inputTransfer==TransferFunction::Linear && s.cst->outputTransfer==TransferFunction::Linear));
        stages_.push_back(s);
    }
}
QVector3D Baker::target(QVector3D c) const {
    for(const auto &s:stages_) {
        auto v=c;
        if(s.neutral)for(int ch=0;ch<3;ch++)v[ch]=std::clamp(v[ch],-60000.f,60000.f);
        else v=grade(v,s.primary);
        if(s.cst)v=transformColor(v,*s.cst,s.matrix);
        c=c*(1-s.primary.mix)+v*s.primary.mix;
    }
    return c;
}
Coefficients Baker::bake(const Coefficients &source,bool &analytic) const {
    analytic=linear_;
    auto result=source;
    if(analytic)for(const auto &s:stages_) {
        if(!bounded(result)){analytic=false;break;}
        if(!s.cst)continue;
        auto transformed=matrixTransform(result,s.matrix);
        if(!bounded(transformed)){analytic=false;break;}
        for(int k=0;k<16;k++)for(int c=0;c<3;c++)result[k][c]=result[k][c]*(1-s.primary.mix)+transformed[k][c]*s.primary.mix;
    }
    if(!analytic)return projection_.fit([&](const Basis &b){return target(color(source,b));});
    for(auto &a:result)for(auto &v:a)v=float(v);
    return result;
}
}
