# SH3 bake / tracked Window experiment

Isolated, opt-in research tools for `codex/explore-sh3-window-bake`.
They reuse `sl::grade`, `Node::windowWeight`, animation interpolation and
`trackWindow`; there is no second implementation of the desktop color controls.
The desktop now supports SH0/SH3 preview and global SH3 export, including CST.
See [production export](../../docs/SH3_CST_EXPORT.md). This experiment retains
the additional tracked-Window temporal approximation policies.

## Build and test

From the repository root, with the existing Qt build configured:

```sh
cmake -S . -B build/app -DSPLATLIGHT_BUILD_SH3_EXPERIMENT=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build/app --target splatlight_sh3_bake sl_sh3_bake_tests --parallel 6
ctest --test-dir build/app -R '^(sh3_bake_experiment|core|project_codec|color_transform)$' --output-on-failure
python3 experiments/sh3_bake/run_experiments.py \
  --binary build/app/splatlight_sh3_bake \
  --out artifacts/sh3-validation-new \
  --source /path/to/cook_spinach_full_sh3_opt.ply
python3 experiments/sh3_bake/test_lifetime_cli.py --binary build/app/splatlight_sh3_bake
```

Omit `--source` to run only deterministic synthetic CLI/file tests. `--out`
must be a new directory. Python needs only its standard library. The optional
real-asset suite expects the referenced spinach asset's geometry and duration;
it is a reproducible case study, not a generic test of arbitrary scenes.

## Sample, grade, export

```sh
build/app/splatlight_sh3_bake \
  --input /path/to/cook_spinach_full_sh3_opt.ply \
  --end 9.966667 --sample 8192 --gamma .3 --directions 128 \
  --output /path/to/NEW-diagnostic-subset.ply \
  --report /path/to/NEW-report.json \
  --save-recipe /path/to/NEW-recipe.json
```

`--sample` defaults to 2048; `--sample 0` processes the full file. The subset
is a diagnostic sample, not a complete renderable replacement scene. Sampling
is seeded random selection across the file, not the first records of a
temporally/Morton-sorted asset. Subsets have updated vertex counts and drop
invalidated `layout*`/`optimized_from` comments and opaque trailers.

A full-file bake preserves the original header, geometry, motion, opacity,
unknown properties and trailer byte-for-byte; only the 48 SH floats change.
Output is atomic and refuses existing paths. No source is overwritten. A
`.4dv.json` camera/playback sidecar is not copied automatically.

The parser accepts vertex-only binary little-endian float32 PLY with complete
SH3, even with reordered properties. It rejects missing/nonfinite SH or used
trajectory fields and truncated payloads. It streams source records; full-file
percentile statistics still retain one double per Gaussian, and `--track`
additionally loads the selected geometry into memory. This is a CPU research
implementation, not a production streaming/GPU performance claim.

## Recipes and tracking

Recipes use a separate explicit format:

```json
{
  "format": "splatlight-sh3-experiment",
  "version": 1,
  "start": 0,
  "end": 2,
  "windowPolicy": "strict",
  "colorPolicy": "signed-source-rgb",
  "document": {
    "nodes": [{
      "exposure": 0.5,
      "window": {
        "enabled": true,
        "shape": "ellipsoid",
        "center": [0, 0, 0],
        "radius": [1, 1, 1],
        "feather": 0.25
      }
    }]
  }
}
```

Use `--recipe file.json` instead of the exposure/gamma/shadows flags. The full
existing `Document` schema, including CST, serial nodes, multiple Windows,
rotation, feather, inversion and keys, is accepted. `--save-recipe` writes the
normalized document, range, color policy and Window policy for reuse. This is a separate experimental recipe, not a desktop project.
Explicit CLI range/Window policy flags override saved values. `--nonnegative`
can enable the alternate clamped policy; to return to signed policy, change
the recipe's `colorPolicy`. `--input` remains explicit, allowing a recipe to be
applied intentionally to another asset. Sampling/fit settings are in the report,
not the recipe.

`--track --track-fps 30` runs the existing translation tracker on the selected
sample's geometry and the selected node/Window, replaces that Window's keys,
then audits and bakes. Failed tracking aborts; partial results are not applied.
No drawing interface is introduced by this experiment. The production UI
already draws/tracks Windows on SH0 and SH3 scenes; production PLY export
continues to reject active Windows.

## What the policies mean

- `strict` (default): each Gaussian's node weights must have a sufficient
  interval-wise invariance certificate. Fixed radius/orientation and relative
  position certify feather weights; convex core/exterior bounds certify 1/0
  weights. All Window key times split the interval. The complete requested
  interval is checked, including invisible temporal tails. This is conservative:
  rotating/scaling windows and some unchanged unions may be rejected. Float32
  transforms use a stated `1e-6` weight tolerance. Uncertified is not synonymous
  with definitely variable.
- `freeze-peak`: freeze each Gaussian's weights at its own temporal-opacity
  peak, clamped to the requested interval; for static Gaussians use the start.
  This is explicitly a change in selection semantics. It can approximate a
  tracked edit but cannot reproduce a sweeping mask. The report compares frozen
  and actual weights/color over time.
- `visible-strict`: use the same sufficient certificate, but only within the
  analytic interval where `alpha(t) >= --alpha-cutoff` (default .01, matching
  the desktop renderer's cutoff). Gaussians below cutoff throughout the clip
  retain their original coefficients. Distinct short-lived Gaussians can replace
  one another; their memberships need not be constant outside their own lifetimes.
  This certifies the cutoff renderer's temporal behavior, not nonzero mathematical
  tails or players with different thresholds. Angular nonlinear fitting is still
  approximate.
- `lifetime-fit`: average the **final graded RGB** over each Gaussian's effective
  lifetime with `alpha(t)^2 dt` weights, then project the target onto SH3. This
  approximates time-varying selection. For a single node it is equivalent to an
  alpha-squared weighted mask average; nonlinear serial nodes require averaging
  their final outputs instead. This proxy does not include projected footprints,
  occlusion, or inter-Gaussian error cancellation.

`--lifetime-samples 64` controls midpoint quadrature, split at Window key times.
The weighted audit uses `2*N+1` subdivisions with two-point Gauss quadrature
and 16 held-out directions. Each record is sampled inside its own effective
interval, so very short lifetimes do not disappear between clip-wide frame
samples. Integrals include bin duration `dt`; adding keys does not bias the fit.
Use `--lifetime-audit` to measure the same weighted errors with an older policy.
Reports separate all-record and affected-record weighted errors, angular fit
error against the time-averaged target, and the temporal residual even before
restricting the target to SH3. They are sampled per-Gaussian proxies, not image
metrics or rigorous maximum-error guarantees. `alphaCutoff` is saved in recipes.

```sh
build/app/splatlight_sh3_bake \
  --input /path/to/source.ply --recipe /path/to/tracked.recipe.json \
  --window-policy lifetime-fit --alpha-cutoff .01 --lifetime-samples 64 \
  --sample 32768 --output /path/to/NEW-lifetime-subset.ply \
  --report /path/to/NEW-lifetime-report.json --save-recipe /path/to/NEW-lifetime.recipe.json
```

Strict only guards **temporal selection**, not nonlinear angular fit quality.
The exported PLY retains the entire source animation; a shorter audit interval
does not trim it. Temporal certification applies only to that interval. Use the
full intended playback range when assessing a deliverable.
There is no automatic angular quality gate in this research tool. Read the
errors before using an exported result. Any effective node that fails the strict
certificate prevents the whole output file from being committed. The diagnostic
report and requested recipe are still saved. Exit codes: 0 permitted, 2 Window
certificate not satisfied, 1 input/I/O/tracker failure.

Fitting uses Fibonacci sphere directions and a reusable QR least-squares
projection onto 16 RGB SH coefficients. The `+0.5` DC convention is handled
explicitly. Nonlinear grade targets reuse the actual CPU color pipeline;
coefficients are quantized to float32 before validation. Neutral/bypassed edits
preserve original coefficients when the working-range clamp is inactive.

Validation uses a distinct rotated sphere with 257 directions by default.
Temporal diagnostics sample uniform times, keys, each Gaussian's peak and
half-sigma offsets, restrict to temporal alpha >= .01, and use 16 held-out
directions. Finite validation samples cannot certify unsampled extrema.
Reported errors are per-Gaussian RGB, not rendered pixels, PSNR, perceptual
differences, or a claim about the actual camera path. The standard-viewer metric
also tests a nonnegative RGB convention; this exposes clamp-order differences.

See [the findings](../../docs/SH3_BAKE_EXPLORATION.md) and the committed
[measured summary](results-2026-10-17.json).
The [lifetime follow-up](../../docs/SH3_LIFETIME_FOLLOWUP.md) corrects the overly
conservative whole-clip Window criterion and includes full-clip sample results.
