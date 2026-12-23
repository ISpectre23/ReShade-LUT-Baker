"""Check a Baker TEX or raw RGBA16F payload against the Python reference."""
import argparse
import hashlib
import json
from pathlib import Path

import numpy as np

from validate_wilds_tex import load_wilds_tex
from wilds_reference_math import cubic, de00, lab, trilinear


ROOT = Path(__file__).resolve().parents[1]
REGRESSION = ROOT / "tests" / "wilds"
FIXTURES = REGRESSION / "fixtures"
PAYLOAD_SIZE = 557568


def digest(data):
    return hashlib.sha256(data).hexdigest()


def read_payload(path, decoder=None, codec=None):
    with path.open("rb") as source:
        signature = source.read(4)
        if signature != b"TEX\x00":
            data = signature + source.read(PAYLOAD_SIZE - len(signature) + 1)
    if signature == b"TEX\x00":
        data = load_wilds_tex(path, decoder, codec).payload
    if len(data) != PAYLOAD_SIZE:
        raise ValueError("Expected 557568 bytes (33³ RGBA16F, 512 bytes per row).")
    rgba = words(data)
    if not (rgba[..., 3] == 0x3c00).all():
        raise ValueError("RGBA16F alpha must be exactly one.")
    if not (rgb(data) >= 0).all() or not (rgb(data) <= 1).all():
        raise ValueError("RGBA16F RGB must be finite and in [0,1].")
    return data


def words(data):
    return np.frombuffer(data, "<u2").reshape(33, 33, 256)[..., :132].reshape(33, 33, 33, 4)


def rgb(data):
    return words(data).view("<f2")[..., :3].astype(float)


def delta(colors, target):
    return de00(lab(colors), lab(target))


def fixture(manifest, name):
    directory = ROOT / "fixtures" if name in ("CommonHDR.rgba16f", "f_v2.bin") else FIXTURES
    data = (directory / name).read_bytes()
    if digest(data) != manifest["files"][name]:
        raise ValueError(f"Fixture SHA-256 mismatch: {name}")
    return data


def load_model(manifest):
    return np.frombuffer(fixture(manifest, "f_v2.bin"), "<f8").reshape(33, 33, 33, 3)


def check(case, path, decoder=None, codec=None, *, reference_regression=False):
    manifest = json.loads((REGRESSION / "manifest.json").read_bytes())
    passed = {}
    actual = read_payload(path, decoder, codec)
    result = {"sha256": digest(actual)}
    if case.startswith("identity") or case == "empty":
        passed["byte_exact"] = result["sha256"] == manifest["neutral_sha256"]
    else:
        info = manifest["cases"][case]
        golden = fixture(manifest, info["golden"])
        result["golden_sha256"] = digest(golden)
        result["byte_exact"] = actual == golden
        changed = np.any(words(actual) != words(golden), axis=-1).ravel()
        changed_count = int(changed.sum())
        result["identical_texels"] = len(changed) - changed_count
        table = rgb(actual)
        model = load_model(manifest)
        intended = np.frombuffer(fixture(manifest, info["targets"]), "<f8").reshape(-1, 3)
        actual_error = delta(cubic(table.reshape(-1, 3)[changed], model), intended[changed])
        golden_error = delta(cubic(rgb(golden).reshape(-1, 3)[changed], model), intended[changed])
        difference = np.abs(actual_error - golden_error)
        result["max_abs_objective_delta_e00_difference"] = float(difference.max(initial=0))
        result["max_delta_e00_between_outputs"] = float(delta(
            cubic(table.reshape(-1, 3)[changed], model),
            cubic(rgb(golden).reshape(-1, 3)[changed], model)).max(initial=0))
        within_reference_tolerance = bool(np.all(difference <= .02))
        result["objective_delta_e00_difference_le_0_02"] = within_reference_tolerance
        rows = np.frombuffer(actual, "<u2").reshape(-1, 256)
        passed["zero_row_padding"] = not bool(rows[:, 132:].any())
        if reference_regression:
            passed["changed_texels_le_2"] = changed_count <= 2
        if reference_regression or case in ("soft", "vivid"):
            passed["objective_delta_e00_difference_le_0_02"] = within_reference_tolerance
        if case in ("soft", "vivid"):
            refs = json.loads(fixture(manifest, f"{case}_reference.json"))
            slots = table.reshape(-1, 3)[[row["texel"] for row in refs]]
            target = np.asarray([row["rgb10"] for row in refs]) / 1023
            p95 = float(np.quantile(delta(cubic(slots, model), target), .95))
            result["measured_texels_p95"] = p95
            passed["measured_texels_p95_le_2"] = p95 <= 2
        else:
            for name, quantile, limit in (
                ("random", 1, 3), ("night", .99, 2), ("highlights", .95, manifest["day_v1_p95"]+.1),
            ):
                rows = np.frombuffer(fixture(manifest, name+".bin"), "<f8").reshape(-1, 6)
                error = delta(cubic(trilinear(table, rows[:, :3]), model), rows[:, 3:])
                value = float(np.quantile(error, quantile))
                result[name] = {"samples": len(rows), "quantile": quantile, "value": value, "limit": limit}
                passed[name] = value <= limit
    result["checks"] = passed
    result["pass"] = all(passed.values())
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("case", choices=("soft", "vivid", "real", "identity17", "identity33", "empty"))
    parser.add_argument("candidate", type=Path)
    backend = parser.add_mutually_exclusive_group()
    backend.add_argument("--decoder", type=Path, help="path to wilds_tex_validate.exe")
    backend.add_argument("--codec", type=Path, help="path to Microsoft's dstorage.dll with dstoragecore.dll beside it")
    args = parser.parse_args()
    try:
        result = check(args.case, args.candidate, args.decoder, args.codec)
    except (OSError, ValueError) as error:
        parser.exit(2, f"Invalid input: {error}\n")
    print(json.dumps(result, indent=2))
    return 0 if result["pass"] else 1


if __name__ == "__main__":
    raise SystemExit(main())

