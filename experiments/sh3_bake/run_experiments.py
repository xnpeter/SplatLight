#!/usr/bin/env python3
"""Reproducible CLI/byte-preservation tests and optional real-asset experiments.

Standard library only. Writes to a NEW directory, never rewrites source assets.
The binary reuses SplatLight's actual grade/Window math, not a Python translation.
"""
import argparse
import hashlib
import json
from pathlib import Path
import random
import struct
import subprocess


def read_ply(path):
    with path.open("rb") as f:
        header = bytearray()
        fields = []
        count = 0
        while True:
            line = f.readline()
            if not line:
                raise ValueError("truncated header")
            header += line
            parts = line.split()
            if parts[:2] == [b"element", b"vertex"]:
                count = int(parts[2])
            if parts[:1] == [b"property"]:
                fields.append(parts[2].decode())
            if line.strip() == b"end_header":
                break
        return bytes(header), fields, count


def recipe(path, end_center):
    window = dict(enabled=True, center=[0, 0, 0], radius=[1, 1, 1],
                  rotation=[0, 0, 0], feather=.25, featherOut=0, shape="ellipsoid")
    keys = [dict(time=t, center=c, radius=[1, 1, 1], rotation=[0, 0, 0])
            for t, c in [(0, [0, 0, 0]), (1, end_center)]]
    node = dict(exposure=1, window=window, windowKeys=keys)
    path.write_text(json.dumps(dict(format="splatlight-sh3-experiment", version=1,
                                   document=dict(nodes=[node]))))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--source", type=Path)
    args = parser.parse_args()
    binary = args.binary.resolve()
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=False)

    def run(name, source, *flags, expected=0):
        report = out / f"{name}.json"
        command = [str(binary), "--input", str(source), "--report", str(report), *map(str, flags)]
        result = subprocess.run(command, capture_output=True, text=True)
        assert result.returncode == expected, (command, result.returncode, result.stderr)
        return json.loads(report.read_text())

    fields = ["x", "y", "z", "f_dc_0", "f_dc_1", "f_dc_2"]
    fields += [f"f_rest_{i}" for i in range(45)]
    fields += ["opacity", "scale_0", "scale_1", "scale_2", "rot_0", "rot_1", "rot_2", "rot_3",
               "t", "t_scale", "motion_0", "motion_1", "motion_2", "custom_tag"]
    random.Random(17).shuffle(fields)
    count = 32
    header = ("ply\nformat binary_little_endian 1.0\ncomment layout test\n"
              f"element vertex {count}\n" + "".join(f"property float {p}\n" for p in fields) + "end_header\n").encode()
    payload = bytearray()
    for i in range(count):
        values = {k: 0 for k in fields}
        values.update(x=.875 if i % 2 == 0 else -5, opacity=2, t_scale=2, motion_0=1,
                      rot_0=1, custom_tag=i+.125)
        for ch in range(3):
            values[f"f_dc_{ch}"] = (.3+.15*ch-.5)/.28209479177387814
            for k in range(15):
                values[f"f_rest_{ch*15+k}"] = .005*((i+k+ch) % 7-3)
        payload += struct.pack("<"+"f"*len(fields), *(values[k] for k in fields))
    source = out / "fixture.ply"
    source.write_bytes(header+payload+b"OPAQUE-TRAILER\x00\xff")
    digest = hashlib.sha256(source.read_bytes()).hexdigest()
    baked = out / "affine.ply"
    affine = run("affine", source, "--end", 1, "--sample", 0, "--exposure", 1, "--output", baked)
    assert affine["angular_error"]["max_abs"] < 2e-6
    data = baked.read_bytes()
    assert data[:len(header)] == header
    assert data[-16:] == source.read_bytes()[-16:]
    for row in range(count):
        for col, field in enumerate(fields):
            at = len(header)+(row*len(fields)+col)*4
            if not field.startswith(("f_dc_", "f_rest_")):
                assert data[at:at+4] == source.read_bytes()[at:at+4], field
            else:
                old = struct.unpack_from("<f", source.read_bytes(), at)[0]
                new = struct.unpack_from("<f", data, at)[0]
                expected = old*2 + (.5/.28209479177387814 if field.startswith("f_dc_") else 0)
                assert abs(new-expected) < 2e-6, (field, new, expected)
    co = out / "co-moving.recipe.json"
    sweep = out / "sweeping.recipe.json"
    recipe(co, [1, 0, 0]);recipe(sweep, [2, 0, 0])
    saved = out / "co-moving-saved.recipe.json"
    constant = run("constant-window", source, "--end", 1, "--sample", 0, "--recipe", co,
                   "--output", out / "constant-window.ply", "--save-recipe", saved)
    assert constant["certified_constant_weights"] == count
    assert constant["combined_temporal_angular_error"]["max_abs"] < 2e-6
    reloaded = run("reloaded", source, "--sample", 0, "--recipe", saved)
    assert reloaded["angular_error"] == constant["angular_error"]
    assert reloaded["interval"] == constant["interval"]
    clamped_recipe = out / "nonnegative-saved.recipe.json"
    clamped = run("nonnegative-neutral", source, "--end", 1, "--sample", 0,
                  "--nonnegative", "--save-recipe", clamped_recipe)
    clamped_reload = run("nonnegative-reloaded", source, "--sample", 0, "--recipe", clamped_recipe)
    assert clamped_reload["color_policy"] == clamped["color_policy"]
    assert clamped_reload["angular_error"] == clamped["angular_error"]
    rejected = out / "must-not-exist.ply"
    strict = run("sweeping-rejected", source, "--end", 1, "--sample", 0, "--recipe", sweep,
                 "--output", rejected, expected=2)
    assert strict["uncertified_weights"] > 0 and not rejected.exists()
    frozen = run("sweeping-frozen", source, "--end", 1, "--sample", 0, "--recipe", sweep,
                 "--window-policy", "freeze-peak", "--output", out / "sweeping-frozen.ply")
    assert frozen["temporal_freeze_error"]["max_abs"] > .1
    subset = out / "subset.ply"
    run("subset", source, "--end", 1, "--sample", 7, "--output", subset)
    subset_header, _, subset_count = read_ply(subset)
    assert subset_count == 7 and b"comment layout" not in subset_header
    # Existing destination and truncated/non-finite source are hard errors.
    safety_cases = []
    bad = out / "truncated.ply";bad.write_bytes(header+payload[:32])
    nan = out / "nan.ply";invalid = bytearray(source.read_bytes())
    struct.pack_into("<f", invalid, len(header)+fields.index("f_rest_4")*4, float("nan"))
    nan.write_bytes(invalid)
    for name, src, flags in [("existing-output", source, ["--output", source]),
                             ("truncated", bad, []), ("nonfinite", nan, [])]:
        result = subprocess.run([str(binary), "--input", str(src), "--report", str(out/f"bad-{name}.json"),
                                 "--end", "1", "--sample", "0", *map(str, flags)], capture_output=True, text=True)
        assert result.returncode == 1, (name, result.stderr)
        safety_cases.append(name)
    assert hashlib.sha256(source.read_bytes()).hexdigest() == digest
    summary = dict(cli_tests="passed", safety_cases=safety_cases, affine=affine["angular_error"],
                   co_moving=constant["combined_temporal_angular_error"], sweep=frozen["temporal_freeze_error"])
    if args.source:
        runs = []
        for name, flags in [
            ("identity", []), ("exposure1", ["--exposure", 1]),
            ("gamma03-64", ["--gamma", .3, "--directions", 64]),
            ("gamma03-128", ["--gamma", .3]),
            ("gamma03-512", ["--gamma", .3, "--directions", 512]),
            ("gamma1", ["--gamma", 1]),
            ("shadows50", ["--shadows", 50]),
            ("gamma03-nonnegative", ["--gamma", .3, "--nonnegative"]),
        ]:
            r = run("spinach-"+name, args.source, "--end", 9.966667, "--sample", 8192, *flags)
            runs.append(dict(name=name, angular=r["angular_error"], viewer=r["standard_viewer_error"],
                             p95=r["per_gaussian_rmse_p95"], seconds=r["elapsed_seconds"]))
            print(name, r["angular_error"], flush=True)
        summary["real_asset"] = runs
        # Geometry-selected diagnostic Window, not a user-reviewed semantic mask.
        tracked_recipe = out / "spinach-track-initial.recipe.json"
        tracked_recipe.write_text(json.dumps(dict(format="splatlight-sh3-experiment", version=1,
            document=dict(nodes=[dict(exposure=.5, gamma=[0, 0, .3], window=dict(
                enabled=True, center=[-3.01392, 1.63156, .28109], radius=[1.5]*3,
                feather=.25, featherOut=0, shape="ellipsoid"))]))))
        saved_track = out / "spinach-tracked.recipe.json"
        tracked = run("spinach-tracked-strict", args.source, "--end", 2, "--sample", 32768,
                      "--recipe", tracked_recipe, "--track", "--save-recipe", saved_track, expected=2)
        assert tracked["tracking"]["keys"] == 61
        assert tracked["sampled_variable_weight_records"] > 0
        approximate = run("spinach-tracked-frozen", args.source, "--sample", 32768,
                          "--recipe", saved_track, "--window-policy", "freeze-peak",
                          "--output", out / "spinach-tracked-frozen-sample.ply",
                          "--save-recipe", out / "spinach-tracked-frozen.recipe.json")
        assert approximate["output_written"]
        summary["real_tracking"] = dict(tracking=tracked["tracking"],
            certified=tracked["certified_constant_weights"], uncertified=tracked["uncertified_weights"],
            observed_variable=tracked["sampled_variable_weight_records"],
            selected_at_peak=tracked["frozen_selected_records"],
            temporal_error=tracked["temporal_freeze_error"],
            combined_error=tracked["combined_temporal_angular_error"])
    (out/"summary.json").write_text(json.dumps(summary, indent=2))
    print(json.dumps(summary, indent=2))


if __name__ == "__main__":
    main()
