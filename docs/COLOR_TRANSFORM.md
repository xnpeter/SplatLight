# Color Space Transform

CST is a typed effect attached to an existing grading node, evaluated on each Gaussian's RGB before alpha compositing. Its operation is input transfer decoding → linear RGB gamut/white conversion → output transfer encoding. It does not implement tone mapping, gamut compression, camera RAW development, a display rendering transform, or an OFX host. Nonlinear conversion before alpha blending differs from conversion of the composited image. Training RGB carries no inferred camera encoding; the initial Rec.709/Linear → Rec.709/Linear effect is an exact identity.

## Implemented encodings

Independent gamut and transfer selectors deliberately permit explicit combinations. Gamut codes are Rec.709/sRGB (0), Rec.2020 (1), ACES AP0 (2), ACES AP1 (3), ARRI Wide Gamut 3 (4), ARRI Wide Gamut 4 (5), Sony S-Gamut3.Cine (6), Canon Cinema Gamut (7). The transfer codes are Linear (0), sRGB (1), BT.709 camera OETF (2), zero-black Gamma 2.4 (3), ARRI LogC3 EI800 (4), ARRI LogC4 (5), Sony S-Log3 (6), Canon Log full range (7), Canon Log 2 full range (8), Canon Log 3 full range (9). Integer codes are shared by the CPU and GPU; serialized files use stable string IDs, never UI labels.

LogC3 is specifically SUP3 exposure-value conversion at EI800. It is not an EI-independent decoder and does not represent the sensor-signal variant. Sony S-Gamut3.Cine is the original published gamut, not VENICE-specific primaries. Canon curves normalize linear RGB to reflection: the white paper's scene-linear variable is `reflection / 0.9`; the inverse multiplies by 0.9, also matching the Academy's Canon transforms. Therefore linear reflection 0.18 encodes to the published 18% grey code value (351 for Canon Log/Log3, 407 for Log2). Full-range normalized signal is used; there is no hidden 64–940 legal-range scaling.

Matrices are derived in double precision from the published xy primaries and white, then packed as float coefficients. `QMatrix3x3(row,column)` describes column-vector multiplication. D65 is (0.3127, 0.3290); AP0/AP1 use the ACES white (0.32168, 0.33767), often called D60. Optional adaptation uses CAT02, chosen to match ARRI's official AWG4→AP0 reference and the Academy's Canon transforms. Disabling adaptation performs the direct XYZ conversion and intentionally does not preserve neutral RGB between different whites.

## Extended values and numerical policy

Negative and HDR floating values survive the matrix stage within the renderer’s finite working range. For nonidentity effects, decoded linear values, matrix results, and encoded values are each bounded to ±60000. This also bounds infinities from extreme exponential inputs before matrix multiplication, preventing `0 * infinity` NaNs. Identity/disabled effects preserve their input exactly. LogC3 and S-Log3 extend their published linear toe; LogC4 uses its official negative linear branch; Canon's published mirrored log branches preserve negatives. sRGB/BT.709 extend their linear toe for all negative values. Gamma 2.4 uses a signed power extension. These extensions are explicit floating processing policies, not claims that camera files can store arbitrary negative code values. Values above one follow the analytic branches, with no camera saturation or signal-quantization simulation. The standalone scalar curve functions remain analytic and can overflow outside their normal domain; the full transform applies the finite range policy. All registry options are implemented; unsupported encodings are never silently mapped to Linear.

Published piecewise constants are kept as published, including their rounding. This creates minute knot discontinuities (notably BT.709). Exact same-gamut/same-transfer effects bypass decoding and encoding, preserving identity exactly. Disabled effects also bypass exactly. Public CST operations reject invalid in-memory enum values with `std::invalid_argument`; `validColorSpaceTransform()` supports cheap validation before GPU packing. Scalar curve functions expect a valid enum.

## Persistence

CST objects require exactly `type: "color-space-transform"`, `version: 1`, `stage: "gaussian"`, boolean `enabled`, boolean `chromaticAdaptation`, and string `inputGamut`, `outputGamut`, `inputTransfer`, `outputTransfer`. Unknown or missing fields, unknown IDs, invalid types and unsupported versions/stages are errors. Parsing is atomic: failure leaves the destination unchanged. There is no effect inferred from a missing effect in a legacy project.

## PLY export

Global SH3 CST is supported by the production exporter. Neutral primaries with
Linear-to-Linear CST use an analytic transformation of all 16 RGB SH coefficient
vectors, with the +0.5 DC bias handled explicitly. Node mixes and serial CSTs
are included. A conservative all-direction working-range bound guards each
intermediate matrix result; possible clamping falls back to fitting.
Nonlinear curves and other primary adjustments use 128-direction QR projection.
The exporter audits up to 1024 distributed source records using 257 separate
sphere directions after float32 quantization. These are sampled Gaussian RGB
errors, not pixel metrics or a quality guarantee. Windows remain project-only
in the production exporter. See [implementation and real-asset validation](SH3_CST_EXPORT.md).

## Verification

`test_colortransform.cpp` checks manufacturer sample values (including black/grey/white and LogC4 HDR), every analytic curve's negative/toe/HDR round trip, all gamut pairs' round trips, CAT02 white neutrality, ARRI's published AWG4→AP0 matrix, exact default identity, strict JSON and invalid enum rejection. The standalone CPU run passed 896 checks. Integration verification passed all 11 CTest targets and 169 real Metal grading comparisons (every input and output transfer, extreme values, identity, bypass, mix and Windows), with UI save/load/undo/drag-drop smoke checks also passing. Reports are `artifacts/cst-effects-output-parity.json` and `artifacts/cst-effects-ui/smoke.json`. These tests establish agreement with the application CPU reference, not full equivalence with Resolve. The shader functions in `shaders/colortransform.glsl` use the same curve definitions and integer codes.

## Primary references

- [ARRI LogC3 specification, Appendix exposure EI800 table and wide gamut chromaticities](https://www.arri.com/resource/blob/31918/66f56e6abb6e5b6553929edf9aa7483e/2017-03-alexa-logc-curve-in-vfx-data.pdf).
- [ARRI LogC4 specification, January 2025](https://www.arri.com/resource/blob/278790/bea879ac0d041a925bed27a096ab3ec2/2022-05-arri-logc4-specification-data.pdf), equations 2–6 and Appendix B. Its reference gain is the rounded 117.45 mandated by the specification. AWG4 uses its published negative blue y. CAT02 adaptation reproduces the published AP0 matrix.
- [Sony S-Gamut3.Cine/S-Log3 technical summary](https://download.pro.sony/FNGP/protein/1237494271390/1237494271406.pdf), Appendix formula, black/grey/white code table and final-page primaries.
- [Canon Log gamma curves white paper, November 2018](https://downloads.canon.com/nw/learn/white-papers/cinema-eos/white-paper-canon-log-gamma-curves.pdf), Appendix pp.8–9, revised full-range Log2 formula and reflection normalization. The formula images were rendered and inspected directly.
- [Academy Canon Log2 Cinema Gamut transform](https://github.com/ampas/aces-input-and-colorspaces/blob/main/canon/CSC.Canon.CLog2_CGamut_to_ACES.ctl), published Cinema Gamut chromaticities, CAT02 and 0.9 normalization. Constants were independently implemented; no CTL source files or manufacturer LUTs are bundled.
- [ACES2065-1/AP0](https://docs.acescentral.com/encodings/aces2065-1/) and [ACEScg/AP1](https://docs.acescentral.com/encodings/acescg/) chromaticities.
- [ITU-R BT.709-6](https://www.itu.int/rec/R-REC-BT.709-6-201506-I/en), [ITU-R BT.2020](https://www.itu.int/rec/R-REC-BT.2020/en) and [ICC sRGB specification](https://registry.color.org/rgb-registry/files/sRGB.pdf).

## Z CAM limitation

Z-Log / Z-Log2 are not listed as implemented transfer functions. No verified, redistributable official analytic curve or approved reference LUT package has been bundled. A generic logarithm would not constitute Z CAM support. Adding it requires a verified manufacturer reference, redistribution permission if LUTs are necessary, explicit version/camera scope, and matching CPU/GPU reference tests.
