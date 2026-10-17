#!/usr/bin/env python3
"""Integration checks for successive short-lived Gaussians and temporal fitting.

Usage: python3 experiments/sh3_bake/test_lifetime_cli.py --binary build/app/splatlight_sh3_bake
Standard library only; generated PLY files live in an automatically removed temp dir.
"""
import argparse
import json
from pathlib import Path
import struct
import subprocess
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", type=Path, required=True)
    args = parser.parse_args()
    binary = args.binary.resolve()
    with tempfile.TemporaryDirectory(prefix="splatlight-lifetime-") as tmp:
        root = Path(tmp)
        fields = ["x", "y", "z"] + [f"f_dc_{i}" for i in range(3)]
        fields += [f"f_rest_{i}" for i in range(45)]
        fields += ["t", "t_scale", "motion_0", "motion_1", "motion_2", "opacity"]
        header = ("ply\nformat binary_little_endian 1.0\nelement vertex 3\n" +
                  "".join(f"property float {name}\n" for name in fields) + "end_header\n").encode()
        payload = bytearray()
        for position, time in [(0, .2), (2, 1.2), (0, 5)]:
            values = {name: 0 for name in fields}
            values.update(x=position, t=time, t_scale=-3.912023005428146, opacity=2)
            for c in range(3):
                values[f"f_dc_{c}"] = (.25+.1*c-.5)/.28209479177387814
            payload += struct.pack("<"+"f"*len(fields), *(values[k] for k in fields))
        source = root / "handoff.ply"
        original = header+payload+b"OPAQUE-TRAILER"
        source.write_bytes(original)
        window = dict(enabled=True, radius=[1, 1, 1], feather=.25, center=[0, 0, 0])
        keys = [dict(time=t, center=[x, 0, 0], radius=[1, 1, 1], rotation=[0, 0, 0])
                for t, x in [(0, 0), (.4, 0), (1, 2), (2, 2)]]
        recipe = root / "handoff.json"
        recipe.write_text(json.dumps(dict(format="splatlight-sh3-experiment", version=1,
            start=0, end=2, document=dict(nodes=[dict(exposure=1, window=window, windowKeys=keys)]))))

        def run(name, *flags, code=0, input_file=source, recipe_file=recipe):
            report = root / f"{name}-report.json"
            output = root / f"{name}.ply"
            command = [str(binary), "--input", str(input_file), "--recipe", str(recipe_file),
                       "--report", str(report), "--sample", "0", "--output", str(output), *map(str, flags)]
            result = subprocess.run(command, capture_output=True, text=True)
            assert result.returncode == code, (name, result.stderr)
            return json.loads(report.read_text()), output

        strict, no_file = run("strict", "--window-policy", "strict", code=2)
        assert strict["uncertified_weights"] == 3 and not no_file.exists()
        saved = root / "saved-lifetime.json"
        visible, output = run("visible", "--window-policy", "visible-strict", "--alpha-cutoff", .02, "--save-recipe", saved)
        assert visible["active_lifetime_records"] == 2
        assert visible["active_lifetime_certified"] == 2
        assert visible["below_cutoff_entire_interval"] == 1
        data = output.read_bytes()
        stride = len(fields)*4
        # Invisible record stays unchanged; the two different generations are both graded.
        assert data[len(header)+2*stride:] == original[len(header)+2*stride:]
        for row in range(2):
            for col, name in enumerate(fields):
                at = len(header)+row*stride+col*4
                if not name.startswith(("f_dc_", "f_rest_")):
                    assert data[at:at+4] == original[at:at+4]
                elif name.startswith("f_dc_"):
                    old = struct.unpack_from("<f", original, at)[0]
                    new = struct.unpack_from("<f", data, at)[0]
                    assert abs(new-(old*2+.5/.28209479177387814)) < 2e-6
        reloaded, _ = run("reloaded", recipe_file=saved)
        assert reloaded["window_policy"] == "visible-strict"
        assert reloaded["alpha_cutoff"] == .02

        # The sweep actually changes visible weights, so lifetime certification still fails.
        sweep_data = bytearray(original)
        for row in range(3):
            for name, value in dict(x=.875, t=.5, t_scale=-1.3862943611198906).items():
                struct.pack_into("<f", sweep_data, len(header)+row*stride+fields.index(name)*4, value)
        sweep_source = root / "sweep.ply";sweep_source.write_bytes(sweep_data)
        sweep_recipe = root / "sweep.json"
        sweep_recipe.write_text(json.dumps(dict(format="splatlight-sh3-experiment", version=1, start=0, end=1,
            document=dict(nodes=[dict(exposure=1, window=window, windowKeys=[keys[0], keys[2]])]))))
        denied, no_file = run("sweep-denied", "--window-policy", "visible-strict", code=2,
                              input_file=sweep_source, recipe_file=sweep_recipe)
        assert denied["active_lifetime_uncertified"] == 3 and not no_file.exists()
        fitted, _ = run("sweep-fit", "--window-policy", "lifetime-fit", "--lifetime-samples", 128,
                         input_file=sweep_source, recipe_file=sweep_recipe)
        baseline = fitted["weighted_peak_reference_error"]["alpha_squared_weighted_rgb_rmse"]
        error = fitted["weighted_baked_error"]["alpha_squared_weighted_rgb_rmse"]
        assert 0 < error < baseline
        assert source.read_bytes() == original
        print(json.dumps(dict(status="passed", handoff_visible_certified=2,
                              sweep_peak_rmse=baseline, sweep_lifetime_rmse=error)))


if __name__ == "__main__":
    main()
