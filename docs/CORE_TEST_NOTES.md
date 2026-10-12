# Core regression coverage

`tests/test_core.cpp` is a standalone, headless executable linked to Qt Gui for math classes. It uses `QCoreApplication` and `QTemporaryDir`; it does not initialize a GPU or modify user assets.

Validated on Apple Silicon with AppleClang 17 and Qt 6.10.2: **804 assertions passed**. This count includes individual byte-preservation checks, not 804 independent scenarios.

## Covered behavior

- Neutral LGG and document evaluation retain negative RGB and values greater than one, within float tolerance.
- Serial node order changes the result as expected; node enable, mix and global bypass behave independently.
- Color-wheel chroma preserves Rec.709 weighted luminance while master changes it; signed gamma accepts negative input.
- Ellipsoid center, boundary, feather midpoint, translation, unequal radii, rotation, inversion and zero feather.
- Applying a Window actually includes/excludes a grade.
- JSON document roundtrip includes Unicode names, every wheel, primary controls, Window transform and flags, selection and playback state.
- Node limits and selection normalization on load.
- Binary little-endian float32 SH0 PLY with reordered properties, unknown float attributes, dynamic time/motion data, unbounded RGB and non-unit quaternions.
- SH decoding, exponentiated scale/time width, sigmoid opacity, identity and nonidentity quaternion normalization.
- Export changes only the three `f_dc_*` attributes. Header, position, motion, time, scale, original quaternion bytes, opacity, unknown attributes and trailer bytes survive byte-for-byte.
- Exported colors match CPU evaluation and exported dynamic PLY reloads.
- Source overwrite, active-Window baking, higher-order SH, truncated payload and unsupported encoding are rejected.
- Disabled, zero-mix and globally bypassed Windows do not prevent a global bake.

## Not established by these tests

GPU shader parity, render ordering, temporal visibility, large-scene performance, GUI interactions, display color management and Windows execution require separate integration checks. The tests do not establish equivalence with DaVinci Resolve's LGG formulas. They also do not establish whether source color values represent linear light.

A potential implementation risk is baking scenes containing rejected/non-finite records: the loader substitutes invisible placeholders. Export should reject those scenes or otherwise avoid silently baking placeholder colors over the original attributes.

## Run

After the application CMake configuration, build `splatlight_tests` and run `ctest --test-dir <build-directory> --output-on-failure`.
