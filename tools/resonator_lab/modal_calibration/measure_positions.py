import argparse
import csv
import hashlib
import json
from pathlib import Path
import platform
import subprocess

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np
import scipy
from scipy.io import wavfile
from scipy.signal import lfilter


def sha(path):
    with path.open("rb") as source:
        return hashlib.file_digest(source, "sha256").hexdigest()


def load_wave(path, rate, length):
    fs, samples = wavfile.read(path)
    if fs != rate or samples.shape != (length,) or samples.dtype != np.float32:
        raise ValueError(f"Unexpected impulse render format: {path}")
    if not np.isfinite(samples).all():
        raise ValueError(f"Nonfinite impulse render: {path}")
    return samples


def relative_error(actual, expected):
    return float(np.linalg.norm(actual.astype(np.float64) - expected) / np.linalg.norm(expected))


def pursuit(wave, basis, rate, lower, upper):
    span = slice(round(lower * rate), round(upper * rate))
    return np.linalg.lstsq(basis[span], wave[span], rcond=None)[0]


def shape(x, modes):
    return np.sin(np.pi * modes * x)


def response(case, capture, renders, plan, rate, basis, modes):
    n = np.arange(1, len(basis) + 1)
    event = round(rate * plan["event_s"])
    smoothing = 1 - capture["pickup_smooth_coeff"]
    pickup = case["pickup"]
    force = shape(case["excitation"], modes)
    stored = np.asarray(renders[case["id"]]["start_pickup_gains"])
    squared_targets = shape(0.998 * pickup + 0.001, modes) ** 2
    squared = squared_targets + smoothing ** n[:, None] * (stored - squared_targets)
    old_signed = shape(pickup, modes)
    signed = np.tile(old_signed, (len(basis), 1))
    if "pickup_after" in case:
        current = squared[event - 1].copy()
        new_pos = case["pickup_after"]
        tail = smoothing ** n[:len(n) - event, None]
        target = shape(0.998 * new_pos + 0.001, modes) ** 2
        squared[event:] = target + tail * (current - target)
        target_signed = shape(new_pos, modes)
        signed[event:] = target_signed + tail * (old_signed - target_signed)
    return {
        "legacy": np.sum(basis * squared * force ** 2, axis=1),
        "signed": np.sum(basis * signed * force, axis=1),
    }


def inspect_rate(root, capture, plan, matlab):
    rate = capture["rate"]
    length = round(plan["duration_s"] * rate)
    modes = np.arange(1, 1 + len(capture["coefficients"]))
    x = np.zeros(length)
    x[0] = plan["impulse"]
    basis, poles = [], []
    for c in capture["coefficients"]:
        numerator = [c["b0"], c["b1"], c["b2"]]
        denominator = [1, c["a1"], c["a2"]]
        basis.append(capture["output_gain"] * lfilter(numerator, denominator, x))
        pole = np.roots(denominator)[0]
        poles.append({
            "nominal_hz": c["nominal_hz"],
            "pole_hz": float(abs(np.angle(pole)) * rate / (2 * np.pi)),
            "pole_t60_s": float(-3 / (rate * np.log10(abs(pole)))),
        })
    basis = np.column_stack(basis)
    renders = {item["id"]: item for item in capture["renders"]}
    waves, rows, hashes = {}, {}, {}
    for spec in plan["cases"]:
        name = spec["id"]
        expected = response(spec, capture, renders, plan, rate, basis, modes)
        for kind in ("legacy", "signed"):
            path = root / str(rate) / f"{name}-{kind}.wav"
            wave = load_wave(path, rate, length)
            waves[name, kind] = wave
            hashes[f"{rate}/{path.name}"] = sha(path)
            rows[name, kind] = {
                "scipy_relative_rms": relative_error(wave, expected[kind]),
                "matlab_relative_rms": float(matlab[rate, name, kind]),
                "early_modal_weights": pursuit(wave, basis, rate, .12, .36).tolist(),
                "late_modal_weights": pursuit(wave, basis, rate, .80, 1.00).tolist(),
            }
    measures, checks = {}, {}
    for kind in ("legacy", "signed"):
        def weight(name, window="early"):
            return np.asarray(rows[name, kind][f"{window}_modal_weights"])

        reference = abs(weight("reference")[1])
        strike_at_node = abs(weight("strike_center")[1]) / reference
        pickup_at_node = abs(weight("pickup_center")[1]) / reference
        before_move = abs(weight("move_pickup")[1]) / reference
        after_move = abs(weight("move_pickup", "late")[1]) / abs(weight("reference", "late")[1])
        silent_after_move = (abs(weight("strike_center_move_pickup", "late")[1])
                             / abs(weight("reference", "late")[1]))
        excitation_move_error = relative_error(waves["move_excitation", kind], waves["reference", kind])
        swapped_error = relative_error(waves["held_out_swap", kind], waves["held_out", kind])
        alt = root / str(rate) / f"move_pickup-alt-{kind}.wav"
        block_identity = np.array_equal(waves["move_pickup", kind], load_wave(alt, rate, length))
        hashes[f"{rate}/{alt.name}"] = sha(alt)
        measures[kind] = {
            "strike_center_mode_2_relative": float(strike_at_node),
            "pickup_center_mode_2_relative": float(pickup_at_node),
            "before_pickup_move_mode_2_relative": float(before_move),
            "after_pickup_move_mode_2_relative": float(after_move),
            "after_pickup_move_mode_2_relative_when_struck_at_node": float(silent_after_move),
            "move_excitation_without_input_relative_rms": excitation_move_error,
            "exchange_strike_and_pickup_relative_rms": swapped_error,
        }
        checks[kind] = {
            "node_at_least_60_db_down": bool(max(strike_at_node, pickup_at_node, before_move) < .001),
            "pickup_recovers_existing_tail": bool(.98 < after_move < 1.02),
            "moving_pickup_cannot_restore_unexcited_mode": bool(silent_after_move < .001),
            "moving_excitation_does_not_change_existing_tail": excitation_move_error == 0,
            "block_invariant_at_shared_event_sample": bool(block_identity),
            "scipy_wave_match": max(row["scipy_relative_rms"] for (name, k), row in rows.items() if k == kind) < .012,
            "matlab_wave_match": max(row["matlab_relative_rms"] for (name, k), row in rows.items() if k == kind) < .012,
        }
    checks["signed"]["held_out_reciprocity"] = measures["signed"]["exchange_strike_and_pickup_relative_rms"] == 0
    checks["legacy"]["held_out_position_mapping_detectable"] = (
        measures["legacy"]["exchange_strike_and_pickup_relative_rms"] >
        0.0005
    )
    return {"sample_rate": rate, "poles": poles, "measurements": measures, "checks": checks,
            "renders": {f"{name}-{kind}": row for (name, kind), row in rows.items()}}, hashes


def listening_artifacts(output, plan, capture):
    rate = capture["rate"]
    length = round(plan["duration_s"] * rate)
    files = ["reference-legacy", "strike_center-legacy", "pickup_center-legacy",
             "move_pickup-legacy", "strike_center_move_pickup-legacy", "held_out-legacy", "held_out-signed"]
    waves = [load_wave(output / str(rate) / (name + ".wav"), rate, length) for name in files]
    gain = 0.8 / max(float(np.max(np.abs(wave))) for wave in waves)
    for name, wave in zip(files, waves):
        wavfile.write(output / f"listen-{name}.wav", rate, (gain * wave).astype(np.float32))
    gap = np.zeros(rate // 3, dtype=np.float32)
    take = next(i for i, name in enumerate(files) if name == "move_pickup-legacy")
    pair = np.concatenate((waves[take], gap, waves[take + 1]))
    wavfile.write(output / "listen-pickup-tail-pair.wav", rate, (gain * pair).astype(np.float32))

    mode = np.arange(1, 5)
    p = np.linspace(0, 1, 601)
    target_mode = 2
    mode2 = target_mode * np.pi
    t = np.arange(length) / rate
    event = plan["event_s"]
    coeff = capture["coefficients"][target_mode - 1]
    radius = np.sqrt(coeff["a2"])
    smoothing = 1 - capture["pickup_smooth_coeff"]
    show = t < 1.3
    scale = np.where(t < event, 0, 1 - smoothing ** np.maximum(0, 1 + (t - event) * rate))

    fig, axes = plt.subplots(1, 2, figsize=(10.5, 4.1), layout="constrained")
    for m in mode:
        axes[0].plot(p, shape(p, m) ** 2, label=f"Mode {m}", linewidth=1.6)
    axes[0].axvline(.5, color="0.4", linewidth=1, linestyle=":")
    axes[0].set(xlabel="Normalized position", ylabel="Squared spatial weight", title="Center nodes of modes 2 and 4")
    axes[0].legend(loc="lower left", ncols=2)
    ring = radius ** (t * rate)
    axes[1].plot(t[show], ring[show], label="Stored mode-2 envelope", color="#5c5c89", linewidth=1.7)
    axes[1].plot(t[show], (ring * scale * np.sin(mode2 * .25) ** 2)[show],
                 label="Mode 2 at moving pickup", color="#b85b30", linewidth=2)
    axes[1].axvline(event, color="0.4", linewidth=1, linestyle=":")
    axes[1].set(xlabel="Time after impulse (s)", ylabel="Relative amplitude",
                title="Moving the pickup during the tail")
    axes[1].legend(loc="upper right")
    fig.savefig(output / "modal-position-calibration.png", dpi=165)
    plt.close(fig)
    return gain


def main():
    parser = argparse.ArgumentParser(description="Verify four-mode position and tail experiments.")
    parser.add_argument("--engine", type=Path, required=True)
    parser.add_argument("--matlab", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    directory = Path(__file__).resolve().parent
    output = args.output.resolve()
    plan_path = directory / "positions.json"
    subprocess.run([args.engine.resolve(), "--modal-position-calibration", plan_path, output], check=True)
    with (output / "matlab.log").open("w", encoding="utf-8") as log:
        call = "addpath('{}'); verify_positions('{}')".format(
            directory.as_posix().replace("'", "''"), output.as_posix().replace("'", "''"))
        subprocess.run([args.matlab.resolve(), "-wait", "-batch", call],
                       cwd=directory, stdout=log, stderr=subprocess.STDOUT, check=True)
    capture = json.loads((output / "renders.json").read_text(encoding="utf-8-sig"))
    plan = json.loads(plan_path.read_text(encoding="utf-8"))
    if capture["plan"] != plan or [row["rate"] for row in capture["rates"]] != plan["sample_rates"]:
        raise ValueError("The render does not match the frozen experiment")
    with (output / "matlab-positions.csv").open(encoding="utf-8-sig") as source:
        matlab = {(int(row["rate"]), row["id"], row["kind"]): row["relative_rms"] for row in csv.DictReader(source)}
    results, hashes = [], {}
    for row in capture["rates"]:
        result, audio_hashes = inspect_rate(output, row, plan, matlab)
        results.append(result)
        hashes.update(audio_hashes)
    reference_rate = next(row for row in capture["rates"] if row["rate"] == 48000)
    listen_gain = listening_artifacts(output, plan, reference_rate)
    passed = all(all(checks.values()) for row in results for checks in row["checks"].values())
    report = {
        "passed": passed, "scope": "four-mode offline ModalSynth and signed-weight reference",
        "tools": {"python": platform.python_version(), "numpy": np.__version__, "scipy": scipy.__version__,
                  "matlab": (output / "matlab-version.txt").read_text().strip()},
        "hashes": {"manifest": sha(plan_path), "engine": sha(args.engine), "renders": sha(output / "renders.json"),
                   "matlab_positions": sha(output / "matlab-positions.csv"), "wav": hashes},
        "listening_common_gain": listen_gain, "results": results,
    }
    (output / "measurements.json").write_text(json.dumps(report, indent=2, allow_nan=False) + "\n")
    for row in results:
        print(row["sample_rate"], row["checks"])
    return 0 if passed else 1


if __name__ == "__main__":
    raise SystemExit(main())
