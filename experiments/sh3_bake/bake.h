#pragma once
#include "model.h"
#include <array>

// Research path only: the desktop renderer/project color model stays unchanged.
namespace sl::experiment {
using Basis = std::array<double,16>;
using Coefficients = std::array<std::array<double,3>,16>;
Basis basis(QVector3D direction);
QVector3D color(const Coefficients &, const Basis &, bool nonnegative=false);
std::vector<Basis> directions(int count, double phase=0);
struct Trajectory {
    QVector3D position, velocity;
    float centerTime=0, sigma=1, opacity=1;
    bool dynamic=false;
    QVector3D at(float time) const;
    double alpha(float time) const;
};
std::vector<float> weights(const Document &, const Trajectory &, float time);
QVector3D apply(QVector3D, const Document &, const std::vector<float> &);
// Sufficient certificate, not a necessary condition. Entire requested interval,
// including low-opacity tails. No inference from a finite frame sample.
bool constantWindowWeights(const Document &, const Trajectory &, float start, float end);
class Fitter {
public:
    explicit Fitter(int samples);
    Coefficients fit(const Coefficients &, const Document &, const std::vector<float> &,
                     bool nonnegative=false) const;
private:
    std::vector<Basis> samples_;
    std::array<std::vector<double>,16> inverse_;
};
struct Error {
    double squared=0, maximum=0;
    qint64 channels=0;
    void add(QVector3D actual, QVector3D target);
    double rmse() const;
};
}
