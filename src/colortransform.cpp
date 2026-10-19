#include "colortransform.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>
namespace sl {
const QVector<ColorOption> &gamutRegistry() {
  static const QVector<ColorOption> v = {
      {0, "rec709", "Rec.709 / sRGB"},
      {1, "rec2020", "Rec.2020"},
      {2, "aces-ap0", "ACES AP0 (D60)"},
      {3, "aces-ap1", "ACES AP1 (D60)"},
      {4, "arri-wide-gamut-3", "ARRI Wide Gamut 3"},
      {5, "arri-wide-gamut-4", "ARRI Wide Gamut 4"},
      {6, "sony-s-gamut3-cine", "Sony S-Gamut3.Cine"},
      {7, "canon-cinema-gamut", "Canon Cinema Gamut"}};
  return v;
}
const QVector<ColorOption> &transferRegistry() {
  static const QVector<ColorOption> v = {
      {0, "linear", "Linear"},
      {1, "srgb", "sRGB"},
      {2, "bt709", "BT.709 camera OETF"},
      {3, "gamma-2.4", "Gamma 2.4 (zero black)"},
      {4, "arri-logc3-ei800", "ARRI LogC3 (EI 800)"},
      {5, "arri-logc4", "ARRI LogC4"},
      {6, "sony-s-log3", "Sony S-Log3"},
      {7, "canon-log", "Canon Log (full range)"},
      {8, "canon-log2", "Canon Log 2 (full range)"},
      {9, "canon-log3", "Canon Log 3 (full range)"}};
  return v;
}
static double spow(double x, double p) {
  return std::copysign(std::pow(std::abs(x), p), x);
}
// ARRI LogC4 specification (2025), equations 2a–2c; rounded gain is normative.
static constexpr double a4 = (262144. - 16.) / 117.45, b4 = 928. / 1023,
                        c4 = 95. / 1023;
static const double s4 = 7 * std::log(2.) * std::pow(2., 7 - 14 * c4 / b4) /
                         (a4 * b4),
                    t4 = (std::pow(2., 6 - 14 * c4 / b4) - 64) / a4;
double encodeTransfer(double x, TransferFunction f) {
  switch (f) {
  case TransferFunction::Linear:
    return x;
  case TransferFunction::SRGB:
    return x <= .0031308 ? 12.92 * x : 1.055 * std::pow(x, 1 / 2.4) - .055;
  case TransferFunction::BT709:
    return x < .018 ? 4.5 * x : 1.099 * std::pow(x, .45) - .099;
  case TransferFunction::Gamma24:
    return spow(x, 1 / 2.4);
  case TransferFunction::ARRIlogC3:
    return x > .010591 ? .247190 * std::log10(5.555556 * x + .052272) + .385537
                       : 5.367655 * x + .092809;
  case TransferFunction::ARRIlogC4:
    return x < t4 ? (x - t4) / s4 : (std::log2(a4 * x + 64) - 6) / 14 * b4 + c4;
  case TransferFunction::SonySLog3:
    return x >= .01125 ? (420 + std::log10((x + .01) / .19) * 261.5) / 1023
                       : (x * (171.2102946929 - 95) / .01125 + 95) / 1023;
  case TransferFunction::CanonLog: {
    // Canon 2018 Appendix: full-range coefficients; scene linear = reflection /
    // 0.9.
    double z = x / .9;
    return z < 0 ? -.45310179 * std::log10(1 - 10.1596 * z) + .12512248
                 : .45310179 * std::log10(1 + 10.1596 * z) + .12512248;
  }
  case TransferFunction::CanonLog2: {
    // Revised full-range Canon Log2 equation, not the superseded coefficient
    // set.
    double z = x / .9;
    return z < 0 ? -.24136077 * std::log10(1 - 87.099375 * z) + .092864125
                 : .24136077 * std::log10(1 + 87.099375 * z) + .092864125;
  }
  case TransferFunction::CanonLog3: {
    // Published mirrored log / linear toe / positive log segments.
    double z = x / .9;
    return z < -.014   ? -.36726845 * std::log10(1 - 14.98325 * z) + .12783901
           : z <= .014 ? 1.9754798 * z + .12512219
                       : .36726845 * std::log10(1 + 14.98325 * z) + .12240537;
  }
  }
  return x;
}
double decodeTransfer(double x, TransferFunction f) {
  switch (f) {
  case TransferFunction::Linear:
    return x;
  case TransferFunction::SRGB:
    return x <= .04045 ? x / 12.92 : std::pow((x + .055) / 1.055, 2.4);
  case TransferFunction::BT709:
    return x < .081 ? x / 4.5 : std::pow((x + .099) / 1.099, 1 / .45);
  case TransferFunction::Gamma24:
    return spow(x, 2.4);
  case TransferFunction::ARRIlogC3:
    return x > 5.367655 * .010591 + .092809
               ? (std::pow(10., (x - .385537) / .247190) - .052272) / 5.555556
               : (x - .092809) / 5.367655;
  case TransferFunction::ARRIlogC4:
    return x < 0 ? x * s4 + t4
                 : (std::pow(2., 14 * (x - c4) / b4 + 6) - 64) / a4;
  case TransferFunction::SonySLog3:
    return x >= 171.2102946929 / 1023
               ? std::pow(10., (x * 1023 - 420) / 261.5) * .19 - .01
               : (x * 1023 - 95) * .01125 / (171.2102946929 - 95);
  case TransferFunction::CanonLog:
    return (x < .12512248 ? -(std::pow(10., (.12512248 - x) / .45310179) - 1)
                          : (std::pow(10., (x - .12512248) / .45310179) - 1)) /
           (10.1596 / .9);
  case TransferFunction::CanonLog2:
    return (x < .092864125
                ? -(std::pow(10., (.092864125 - x) / .24136077) - 1)
                : (std::pow(10., (x - .092864125) / .24136077) - 1)) /
           (87.099375 / .9);
  case TransferFunction::CanonLog3:
    return (x < .097465473
                ? -(std::pow(10., (.12783901 - x) / .36726845) - 1) / 14.98325
            : x <= .15277891
                ? (x - .12512219) / 1.9754798
                : (std::pow(10., (x - .12240537) / .36726845) - 1) / 14.98325) *
           .9;
  }
  return x;
}
namespace {
using M = std::array<double, 9>;
using V = std::array<double, 3>;
M mul(M a, M b) {
  M c{};
  for (int r = 0; r < 3; r++)
    for (int k = 0; k < 3; k++)
      for (int j = 0; j < 3; j++)
        c[r * 3 + j] += a[r * 3 + k] * b[k * 3 + j];
  return c;
}
V mul(M a, V b) {
  V c{};
  for (int r = 0; r < 3; r++)
    for (int j = 0; j < 3; j++)
      c[r] += a[r * 3 + j] * b[j];
  return c;
}
M inv(M m) {
  double d = m[0] * (m[4] * m[8] - m[5] * m[7]) -
             m[1] * (m[3] * m[8] - m[5] * m[6]) +
             m[2] * (m[3] * m[7] - m[4] * m[6]);
  return {(m[4] * m[8] - m[5] * m[7]) / d, (m[2] * m[7] - m[1] * m[8]) / d,
          (m[1] * m[5] - m[2] * m[4]) / d, (m[5] * m[6] - m[3] * m[8]) / d,
          (m[0] * m[8] - m[2] * m[6]) / d, (m[2] * m[3] - m[0] * m[5]) / d,
          (m[3] * m[7] - m[4] * m[6]) / d, (m[1] * m[6] - m[0] * m[7]) / d,
          (m[0] * m[4] - m[1] * m[3]) / d};
}
V white(ColorGamut g) {
  double x = .3127, y = .329;
  if (g == ColorGamut::ACESAP0 || g == ColorGamut::ACESAP1) {
    x = .32168;
    y = .33767;
  }
  return {x / y, 1, (1 - x - y) / y};
}
// xy primaries in stable ColorGamut order: Rx, Ry, Gx, Gy, Bx, By.
// Sources and version scope are recorded in docs/COLOR_TRANSFORM.md.
M xyz(ColorGamut g) {
  static const double primaries[][6] = {
      {.64, .33, .30, .60, .15, .06},
      {.708, .292, .170, .797, .131, .046},
      {.7347, .2653, 0, 1, .0001, -.077},
      {.713, .293, .165, .830, .128, .044},
      {.684, .313, .221, .848, .0861, -.102},
      {.7347, .2653, .1424, .8576, .0991, -.0308},
      {.766, .275, .225, .800, .089, -.087},
      {.740, .270, .170, 1.140, .080, -.100}};
  const auto &v = primaries[int(g)];
  // Homogeneous XYZ columns avoid dividing by y (AP0 green x=0, y=1).
  // Scale columns so neutral RGB reproduces the specified white at Y=1.
  M m{v[0],
      v[2],
      v[4],
      v[1],
      v[3],
      v[5],
      1 - v[0] - v[1],
      1 - v[2] - v[3],
      1 - v[4] - v[5]};
  V s = mul(inv(m), white(g));
  for (int r = 0; r < 3; r++)
    for (int c = 0; c < 3; c++)
      m[r * 3 + c] *= s[c];
  return m;
}
} // namespace
bool validColorSpaceTransform(const ColorSpaceTransform &t) {
  return !(
      int(t.inputGamut) < 0 || int(t.inputGamut) >= gamutRegistry().size() ||
      int(t.outputGamut) < 0 || int(t.outputGamut) >= gamutRegistry().size() ||
      int(t.inputTransfer) < 0 ||
      int(t.inputTransfer) >= transferRegistry().size() ||
      int(t.outputTransfer) < 0 ||
      int(t.outputTransfer) >= transferRegistry().size());
}
QMatrix3x3 colorTransformMatrix(const ColorSpaceTransform &t) {
  if (!validColorSpaceTransform(t))
    throw std::invalid_argument("Unknown CST enum");
  M m{1, 0, 0, 0, 1, 0, 0, 0, 1};
  if (t.enabled && t.inputGamut != t.outputGamut) {
    M adapt = m;
    if (t.chromaticAdaptation) {
      // CAT02 cone-response matrix; matches ARRI and Academy reference
      // transforms.
      M cat{.7328, .4296, -.1624, -.7036, 1.6975, .0061, .003, .0136, .9834};
      V a = mul(cat, white(t.inputGamut)), b = mul(cat, white(t.outputGamut));
      M d{b[0] / a[0], 0, 0, 0, b[1] / a[1], 0, 0, 0, b[2] / a[2]};
      adapt = mul(inv(cat), mul(d, cat));
    }
    m = mul(inv(xyz(t.outputGamut)), mul(adapt, xyz(t.inputGamut)));
  }
  QMatrix3x3 q;
  for (int r = 0; r < 3; r++)
    for (int c = 0; c < 3; c++)
      q(r, c) = float(m[r * 3 + c]);
  return q;
}
QVector3D transformColor(QVector3D v, const ColorSpaceTransform &t) {
  return transformColor(v,t,colorTransformMatrix(t));
}
QVector3D transformColor(QVector3D v, const ColorSpaceTransform &t, const QMatrix3x3 &m) {
  if (!validColorSpaceTransform(t))
    throw std::invalid_argument("Unknown CST enum");
  if (!t.enabled ||
      (t.inputGamut == t.outputGamut && t.inputTransfer == t.outputTransfer))
    return v;
  V a{decodeTransfer(v.x(), t.inputTransfer),
      decodeTransfer(v.y(), t.inputTransfer),
      decodeTransfer(v.z(), t.inputTransfer)};
  // Bound exponential overflow before a matrix can evaluate zero * infinity.
  for (double &x : a)
    x = std::clamp(x, -60000., 60000.);
  QVector3D out;
  for (int r = 0; r < 3; r++) {
    double x = 0;
    for (int c = 0; c < 3; c++)
      x += m(r, c) * a[c];
    x = std::clamp(x, -60000., 60000.);
    out[r] =
        float(std::clamp(encodeTransfer(x, t.outputTransfer), -60000., 60000.));
  }
  return out;
}
QJsonObject cstToJson(const ColorSpaceTransform &t) {
  if (!validColorSpaceTransform(t))
    throw std::invalid_argument("Unknown CST enum");
  return {{"type", "color-space-transform"},
          {"version", 1},
          {"stage", "gaussian"},
          {"enabled", t.enabled},
          {"inputGamut", gamutRegistry()[int(t.inputGamut)].id},
          {"outputGamut", gamutRegistry()[int(t.outputGamut)].id},
          {"inputTransfer", transferRegistry()[int(t.inputTransfer)].id},
          {"outputTransfer", transferRegistry()[int(t.outputTransfer)].id},
          {"chromaticAdaptation", t.chromaticAdaptation}};
}
bool cstFromJson(const QJsonObject &o, ColorSpaceTransform *out,
                 QString *error) {
  auto fail = [&](QString s) {
    if (error)
      *error = s;
    return false;
  };
  if (!out)
    return fail("Null CST destination");
  if (o.size() != 9 || o.value("type") != "color-space-transform" ||
      o.value("version") != QJsonValue(1) || o.value("stage") != "gaussian")
    return fail("Invalid CST type, version, stage or field count");
  for (const char *key :
       {"enabled", "inputGamut", "outputGamut", "inputTransfer",
        "outputTransfer", "chromaticAdaptation"})
    if (!o.contains(QLatin1String(key)))
      return fail("Missing CST field");
  ColorSpaceTransform t;
  for (auto i = o.begin(); i != o.end(); ++i) {
    const auto k = i.key();
    if (k == "type" || k == "version" || k == "stage")
      continue;
    if (k == "enabled" || k == "chromaticAdaptation") {
      if (!i.value().isBool())
        return fail("CST " + k + " must be boolean");
      (k == "enabled" ? t.enabled : t.chromaticAdaptation) = i.value().toBool();
    } else if (k == "inputGamut" || k == "outputGamut" ||
               k == "inputTransfer" || k == "outputTransfer") {
      if (!i.value().isString())
        return fail("CST " + k + " must be a stable string ID");
      bool gamut = k.endsWith("Gamut"), found = false;
      for (const auto &option : gamut ? gamutRegistry() : transferRegistry())
        if (i.value().toString() == QLatin1String(option.id)) {
          if (gamut)
            (k == "inputGamut" ? t.inputGamut : t.outputGamut) =
                ColorGamut(option.code);
          else
            (k == "inputTransfer" ? t.inputTransfer : t.outputTransfer) =
                TransferFunction(option.code);
          found = true;
          break;
        }
      if (!found)
        return fail("Unknown CST " + k + ": " + i.value().toString());
    } else
      return fail("Unknown CST field: " + k);
  }
  *out = t;
  if (error)
    error->clear();
  return true;
}
} // namespace sl
