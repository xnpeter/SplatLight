#pragma once
#include <QGenericMatrix>
#include <QJsonObject>
#include <QString>
#include <QVector3D>
#include <QVector>
namespace sl {
// Enum codes are also the GPU ABI; JSON stores the registry string IDs.
enum class ColorGamut {
  Rec709 = 0,
  Rec2020,
  ACESAP0,
  ACESAP1,
  ARRIWideGamut3,
  ARRIWideGamut4,
  SonySGamut3Cine,
  CanonCinemaGamut
};
enum class TransferFunction {
  Linear = 0,
  SRGB,
  BT709,
  Gamma24,
  ARRIlogC3,
  ARRIlogC4,
  SonySLog3,
  CanonLog,
  CanonLog2,
  CanonLog3
};
struct ColorOption {
  int code;
  const char *id;
  const char *label;
};
const QVector<ColorOption> &gamutRegistry();
const QVector<ColorOption> &transferRegistry();
struct ColorSpaceTransform {
  bool enabled = true;
  ColorGamut inputGamut = ColorGamut::Rec709, outputGamut = ColorGamut::Rec709;
  TransferFunction inputTransfer = TransferFunction::Linear,
                   outputTransfer = TransferFunction::Linear;
  bool chromaticAdaptation = true;
  bool operator==(const ColorSpaceTransform &) const = default;
};
// Scalar analytic curves; callers must provide a valid enum.
double decodeTransfer(double, TransferFunction);
double encodeTransfer(double, TransferFunction);
// Row/column access; multiplies a column RGB vector after transfer decoding.
QMatrix3x3 colorTransformMatrix(const ColorSpaceTransform &);
QVector3D transformColor(QVector3D, const ColorSpaceTransform &);
// Reuse a matrix prepared by colorTransformMatrix for bulk conversion.
QVector3D transformColor(QVector3D, const ColorSpaceTransform &, const QMatrix3x3 &);
bool validColorSpaceTransform(const ColorSpaceTransform &);
QJsonObject cstToJson(const ColorSpaceTransform &);
// Strict schema, atomic parse: failure leaves the destination unchanged.
bool cstFromJson(const QJsonObject &, ColorSpaceTransform *,
                 QString *error = nullptr);
} // namespace sl
