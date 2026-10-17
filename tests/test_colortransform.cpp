#include "colortransform.h"
#include <cmath>
#include <iostream>
#include <stdexcept>
using namespace sl;
static int count = 0;
static void check(bool b, const char *s) {
  ++count;
  if (!b)
    throw std::runtime_error(s);
}
static void near(double a, double b, double e, const char *s) {
  check(std::isfinite(a) && std::abs(a - b) <= e, s);
}
int main() {
  try {
    for (auto f : transferRegistry())
      for (double x : {-2., -.1, -.02, -.014, -.001, 0., .001, .010591, .01125,
                       .014, .018, .18, .9, 1., 4., 16., 100.})
        near(decodeTransfer(encodeTransfer(x, TransferFunction(f.code)),
                            TransferFunction(f.code)),
             x, 3e-6 * (1 + std::abs(x)), "transfer round trip");
    // Manufacturer published sample values, not values generated from our
    // inverse.
    near(encodeTransfer(0, TransferFunction::ARRIlogC3), .092809, 1e-9,
         "ARRI LogC3 black");
    near(encodeTransfer(.18, TransferFunction::ARRIlogC3), .391007, 2e-6,
         "ARRI LogC3 grey");
    near(encodeTransfer(0, TransferFunction::ARRIlogC4), .0929, .00005,
         "ARRI LogC4 table black");
    near(encodeTransfer(.18, TransferFunction::ARRIlogC4), .2784, .00005,
         "ARRI LogC4 table grey");
    near(decodeTransfer(1, TransferFunction::ARRIlogC4), 469.8, .01,
         "ARRI LogC4 table HDR");
    near(encodeTransfer(0, TransferFunction::SonySLog3) * 1023, 95, 1e-8,
         "Sony black");
    near(encodeTransfer(.18, TransferFunction::SonySLog3) * 1023, 420, 1e-8,
         "Sony grey");
    near(encodeTransfer(.9, TransferFunction::SonySLog3) * 1023, 598, .5,
         "Sony white");
    for (auto f : {TransferFunction::CanonLog, TransferFunction::CanonLog2,
                   TransferFunction::CanonLog3}) {
      int i = int(f) - 7;
      near(encodeTransfer(0, f) * 1023, i == 1 ? 95 : 128, .5,
           "Canon black code");
      near(encodeTransfer(.18, f) * 1023, i == 1 ? 407 : 351, .5,
           "Canon grey code");
      near(encodeTransfer(.9, f) * 1023,
           i == 0   ? 614
           : i == 1 ? 575
                    : 577,
           .5, "Canon white code");
    }
    ColorSpaceTransform t;
    QVector3D v(-.1f, .18f, 18.f);
    check(transformColor(v, t) == v, "default identity exact");
    for (auto a : gamutRegistry())
      for (auto b : gamutRegistry()) {
        t.inputGamut = ColorGamut(a.code);
        t.outputGamut = ColorGamut(b.code);
        auto y = transformColor(QVector3D(1, 1, 1), t);
        for (int c = 0; c < 3; c++)
          near(y[c], 1, 2e-6, "CAT02 neutral");
        auto z = transformColor(v, t);
        std::swap(t.inputGamut, t.outputGamut);
        auto x = transformColor(z, t);
        for (int c = 0; c < 3; c++)
          near(x[c], v[c], 1e-5, "gamut roundtrip");
      }
    t = {};
    t.inputGamut = ColorGamut::ARRIWideGamut4;
    t.outputGamut = ColorGamut::ACESAP0;
    auto m = colorTransformMatrix(t);
    const double official[] = {
        .750957362824734,  .144422786709757,  .104619850465509,
        .000821837079380,  1.007397584885003, -.008219421964384,
        -.000499952143533, -.000854177231437, 1.001354129374970};
    for (int r = 0; r < 3; r++)
      for (int c = 0; c < 3; c++)
        near(m(r, c), official[r * 3 + c], 1e-7,
             "ARRI official CAT02 AP0 matrix");
    for (auto f : transferRegistry())
      for (auto g : transferRegistry()) {
        t.inputTransfer = TransferFunction(f.code);
        t.outputTransfer = TransferFunction(g.code);
        auto extreme = transformColor(QVector3D(-60000, 0, 60000), t);
        for (int c = 0; c < 3; c++)
          check(std::isfinite(extreme[c]) && std::abs(extreme[c]) <= 60000,
                "extreme finite working range");
      }
    t = {};
    t.inputGamut = ColorGamut::ARRIWideGamut4;
    t.outputGamut = ColorGamut::ACESAP0;
    auto j = cstToJson(t);
    ColorSpaceTransform decoded;
    QString error;
    check(cstFromJson(j, &decoded, &error) && decoded == t, "JSON roundtrip");
    for (auto key : j.keys()) {
      auto bad = j;
      bad.remove(key);
      check(!cstFromJson(bad, &decoded), "missing JSON field rejected");
    }
    auto bad = j;
    bad["inputTransfer"] = "z-log2";
    check(!cstFromJson(bad, &decoded), "unknown curve rejected");
    bad = j;
    bad["extra"] = true;
    check(!cstFromJson(bad, &decoded), "unknown field rejected");
    bad = j;
    bad["enabled"] = 1;
    check(!cstFromJson(bad, &decoded), "malformed boolean rejected");
    t.inputGamut = ColorGamut(999);
    check(!validColorSpaceTransform(t), "invalid enum rejected");
    bool threw = false;
    try {
      cstToJson(t);
    } catch (const std::invalid_argument &) {
      threw = true;
    }
    check(threw, "invalid enum cannot serialize");
    std::cout << count << " CST checks passed\n";
    return 0;
  } catch (const std::exception &e) {
    std::cerr << "CST check " << count << ": " << e.what() << '\n';
    return 1;
  }
}
