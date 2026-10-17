// Transfer codes are the stable TransferFunction enum values. See
// docs/COLOR_TRANSFORM.md.
float cstLog10(float x) { return log(x) / log(10.0); }
float spow(float x, float p) { return sign(x) * pow(abs(x), p); }
const float a4 = (262144. - 16.) / 117.45, b4 = 928. / 1023.0,
            c4 = 95. / 1023.0;
const float s4 = 7.0 * log(2.) * pow(2., 7.0 - 14.0 * c4 / b4) / (a4 * b4),
            t4 = (pow(2., 6.0 - 14.0 * c4 / b4) - 64.0) / a4;
float cstEncode(float x, int f) {
  switch (f) {
  case 0:
    return x;
  case 1:
    return x <= .0031308 ? 12.92 * x : 1.055 * pow(x, 1.0 / 2.4) - .055;
  case 2:
    return x < .018 ? 4.5 * x : 1.099 * pow(x, .45) - .099;
  case 3:
    return spow(x, 1.0 / 2.4);
  case 4:
    return x > .010591 ? .247190 * cstLog10(5.555556 * x + .052272) + .385537
                       : 5.367655 * x + .092809;
  case 5:
    return x < t4 ? (x - t4) / s4
                  : (log2(a4 * x + 64.0) - 6.0) / 14.0 * b4 + c4;
  case 6:
    return x >= .01125 ? (420.0 + cstLog10((x + .01) / .19) * 261.5) / 1023.0
                       : (x * (171.2102946929 - 95.0) / .01125 + 95.0) / 1023.0;
  case 7: {
    float z = x / .9;
    return z < 0.0 ? -.45310179 * cstLog10(1.0 - 10.1596 * z) + .12512248
                   : .45310179 * cstLog10(1.0 + 10.1596 * z) + .12512248;
  }
  case 8: {
    float z = x / .9;
    return z < 0.0 ? -.24136077 * cstLog10(1.0 - 87.099375 * z) + .092864125
                   : .24136077 * cstLog10(1.0 + 87.099375 * z) + .092864125;
  }
  case 9: {
    float z = x / .9;
    return z < -.014   ? -.36726845 * cstLog10(1.0 - 14.98325 * z) + .12783901
           : z <= .014 ? 1.9754798 * z + .12512219
                       : .36726845 * cstLog10(1.0 + 14.98325 * z) + .12240537;
  }
  }
  return x;
}
float cstDecode(float x, int f) {
  switch (f) {
  case 0:
    return x;
  case 1:
    return x <= .04045 ? x / 12.92 : pow((x + .055) / 1.055, 2.4);
  case 2:
    return x < .081 ? x / 4.5 : pow((x + .099) / 1.099, 1.0 / .45);
  case 3:
    return spow(x, 2.4);
  case 4:
    return x > 5.367655 * .010591 + .092809
               ? (pow(10., (x - .385537) / .247190) - .052272) / 5.555556
               : (x - .092809) / 5.367655;
  case 5:
    return x < 0.0 ? x * s4 + t4
                   : (pow(2., 14.0 * (x - c4) / b4 + 6.0) - 64.0) / a4;
  case 6:
    return x >= 171.2102946929 / 1023.0
               ? pow(10., (x * 1023.0 - 420.0) / 261.5) * .19 - .01
               : (x * 1023.0 - 95.0) * .01125 / (171.2102946929 - 95.0);
  case 7:
    return (x < .12512248 ? -(pow(10., (.12512248 - x) / .45310179) - 1.0)
                          : (pow(10., (x - .12512248) / .45310179) - 1.0)) /
           (10.1596 / .9);
  case 8:
    return (x < .092864125 ? -(pow(10., (.092864125 - x) / .24136077) - 1.0)
                           : (pow(10., (x - .092864125) / .24136077) - 1.0)) /
           (87.099375 / .9);
  case 9:
    return (x < .097465473
                ? -(pow(10., (.12783901 - x) / .36726845) - 1.0) / 14.98325
            : x <= .15277891
                ? (x - .12512219) / 1.9754798
                : (pow(10., (x - .12240537) / .36726845) - 1.0) / 14.98325) *
           .9;
  }
  return x;
}
