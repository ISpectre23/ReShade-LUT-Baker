"""Verify Wilds TEX exports through the production converter and writer."""

import argparse
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import time

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
from check_payload import FIXTURES, REGRESSION, check, delta, fixture, load_model
from wilds_reference_math import cubic


def check_color_model(manifest):
    # The reference exports use this same model. These measurements are independent of it.
    rows = np.frombuffer(fixture(manifest, "measured_near_gray.bin"), "<f8").reshape(227, 6)
    predicted = cubic(rows[:, :3], load_model(manifest))
    errors = delta(predicted, rows[:, 3:])
    p95, maximum = np.quantile(errors, .95), errors.max()
    print(f"Near-gray measurements (Delta E00): p95={p95:.6f}, max={maximum:.6f}", flush=True)
    if not (p95 <= .7 and maximum <= 1):
        raise RuntimeError("Wilds color model exceeds the near-gray limits (p95 <= 0.7, max <= 1).")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("exporter", type=Path)
    parser.add_argument("decoder", type=Path)
    parser.add_argument("--output", type=Path, help="keep the TEX results in a new directory")
    args = parser.parse_args()
    manifest = json.loads((REGRESSION / "manifest.json").read_bytes())
    for name in manifest["files"]:
        fixture(manifest, name)
    check_color_model(manifest)

    def run(directory):
        for case in ("identity17", "identity33", "empty", "soft", "vivid", "real", "real_float"):
            reference = "real" if case == "real_float" else case
            output = directory / (case + ".tex.241106027")
            command = [args.exporter.resolve(), FIXTURES / (reference + ".cube"), output]
            if case == "real_float":
                command.append("--float-readback")
            started = time.monotonic()
            subprocess.run(command, check=True, timeout=300)
            result = check(reference, output, args.decoder, reference_regression=case in ("soft", "vivid", "real"))
            print(f"{case} ({time.monotonic() - started:.2f} s): {json.dumps(result)}", flush=True)
            if not result["pass"]:
                raise RuntimeError(f"Wilds conversion regression: {case}")

    if args.output:
        args.output.mkdir()
        run(args.output.resolve())
    else:
        with tempfile.TemporaryDirectory(prefix="lut_baker_wilds_reference_") as temporary:
            run(Path(temporary))


if __name__ == "__main__":
    main()
