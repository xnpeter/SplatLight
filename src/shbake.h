#pragma once
#include "model.h"
#include <functional>

namespace sl::sh {
using Basis = std::array<double,16>;
using Coefficients = std::array<std::array<double,3>,16>;
Basis basis(QVector3D direction);
QVector3D color(const Coefficients &,const Basis &,bool nonnegative=false);
std::vector<Basis> directions(int count,double phase=0);
class Projection {
public:
    explicit Projection(int samples=128);
    Coefficients fit(const std::function<QVector3D(const Basis &)> &target) const;
private:
    std::vector<Basis> samples_;
    std::array<std::vector<double>,16> inverse_;
};
// Global nodes only. Analytic path is restricted to neutral primaries + linear CST.
// Any potentially active working-range clamp falls back to angular projection.
class Baker {
public:
    explicit Baker(const Document &);
    Coefficients bake(const Coefficients &,bool &analytic) const;
    QVector3D target(QVector3D) const;
private:
    struct Stage { Node primary; std::optional<ColorSpaceTransform> cst; QMatrix3x3 matrix; bool neutral=false; };
    std::vector<Stage> stages_;
    bool linear_=true;
    Projection projection_;
};
}
