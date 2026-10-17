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
struct Interval {float start=0,end=0;};
// Analytic intersection of alpha(t) >= threshold with the requested clip.
std::optional<Interval> visibleInterval(const Trajectory &,float start,float end,double threshold);
struct TemporalSample {
    float time=0;
    double dt=0,alpha=0;
    std::vector<float> nodeWeights;
    double measure() const {return dt*alpha*alpha;}
};
// Fit: composite midpoint; validation: two-point Gauss quadrature. Split at every
// Window key, with dt weights so keys don't gain spurious statistical importance.
std::vector<TemporalSample> temporalSamples(const Document &,const Trajectory &,Interval,int count,bool validation=false);
QVector3D averageTarget(QVector3D,const Document &,const std::vector<TemporalSample> &,bool nonnegative=false);
class Fitter {
public:
    explicit Fitter(int samples);
    Coefficients fit(const Coefficients &, const Document &, const std::vector<float> &,
                     bool nonnegative=false) const;
    Coefficients fitLifetime(const Coefficients &,const Document &,const std::vector<TemporalSample> &,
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
struct WeightedError {
    double squared=0,mass=0,maxPremultiplied=0;
    void add(QVector3D actual,QVector3D target,const TemporalSample &);
    double rmse() const;
};
}
