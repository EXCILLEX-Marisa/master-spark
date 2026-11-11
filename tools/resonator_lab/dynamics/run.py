"""Build a reproducible offline coupled-mode evidence package."""
import argparse
import hashlib
import json
from pathlib import Path
import platform
import random
import subprocess
import sys

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np
import scipy
from scipy.integrate import solve_ivp
from scipy.io import wavfile

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
sys.path.insert(0, str(HERE.parent))
from single_engine_morph import REFERENCE, REFERENCE_HASH, module_hash, render


def sha256(path):
    with path.open("rb") as source:
        return hashlib.file_digest(source, "sha256").hexdigest()


def coupling_hz(control, time):
    width = control["duration_s"]
    if width == 0:
        return control["end_hz"] + np.zeros_like(time, dtype=float)
    q = np.clip((time - control["start_s"]) / width, 0.0, 1.0)
    return control["start_hz"] + (control["end_hz"] - control["start_hz"]) * q**2 * (3 - 2*q)


def grid(case):
    rate = case["sample_rate"]
    return np.arange(round(case["duration_s"] * rate) + 1) / rate


def scipy_solution(case, carrier):
    t = grid(case)
    delta = 2j*np.pi * (carrier - np.array(case["frequencies_hz"]))
    diagonal = delta - np.log(1000) / np.array(case["t60_s"])

    def derivative(time, state):
        g = 2j*np.pi * coupling_hz(case["coupling"], time)
        return diagonal * state - g * state[::-1]

    result = solve_ivp(derivative, (0, t[-1]), np.array(case["initial_amplitude"], dtype=complex),
                       method="DOP853", t_eval=t, max_step=.0025, rtol=1e-11, atol=1e-13)
    if not result.success:
        raise RuntimeError(result.message)
    return result.y.T.copy()


def trace(path, n):
    components = np.fromfile(path, dtype="<f8").reshape(-1, 4)
    if components.shape != (n, 4) or not np.isfinite(components).all():
        raise ValueError(f"Invalid trace {path}")
    return components[:, ::2] + 1j * components[:, 1::2]


def save_trace(path, state):
    components = np.empty((len(state), 4), dtype="<f8")
    components[:, ::2] = state.real
    components[:, 1::2] = state.imag
    components.tofile(path)


def energy(state):
    return np.abs(state)**2


def project_audio(case, state, carrier):
    return np.real(state.sum(axis=1) * np.exp(-2j*np.pi*carrier*grid(case)))


def oscillator_calibration(case, state, carrier):
    """Measure f0 from audio crossings and T60 from phase-aligned RMS windows."""
    rate = case["sample_rate"]
    x = project_audio(case, state, carrier)
    crossing = np.flatnonzero((x[:-1] >= 0) & (x[1:] < 0))
    indices = crossing + x[crossing] / (x[crossing] - x[crossing+1])
    frequency = (len(indices)-1) * rate / (indices[-1]-indices[0])
    length = rate // 10
    count = len(x) // length
    rms = np.sqrt(np.mean(x[:count*length].reshape(count, length)**2, axis=1))
    slope = np.polyfit(np.arange(count) * length/rate, 20*np.log10(rms), 1)[0]
    return {"frequency_hz": float(frequency), "t60_s": float(-60/slope),
            "initial_a_energy": float(energy(state[0])[0]),
            "initial_b_energy": float(energy(state[0])[1])}


def make_listening(output, cases, states, manifest):
    selected = manifest["listening"]
    # Use the common 1.5 s duration for all listening comparisons.
    signals = {name: project_audio(cases[name], states[name], manifest["carrier_hz"])
               [:round(1.5 * cases[name]["sample_rate"])] for name in selected}
    rms = {name: float(np.sqrt(np.mean(x**2))) for name, x in signals.items()}
    target = min(.08, .90 / max(np.max(np.abs(x))/rms[name] for name, x in signals.items()))
    listening = output / "listening"
    listening.mkdir()
    for name, x in signals.items():
        rate = cases[name]["sample_rate"]
        wavfile.write(listening / f"{name}-raw.wav", rate, x.astype(np.float32))
        wavfile.write(listening / f"{name}-rms.wav", rate, (x * target/rms[name]).astype(np.float32))
    blind = output / "blind"
    blind.mkdir()
    order = list(selected)
    random.Random(manifest["seed"]).shuffle(order)
    mapping = {}
    for index, name in enumerate(order, 1):
        code = f"take-{index:02d}"
        (blind / f"{code}.wav").write_bytes((listening / f"{name}-rms.wav").read_bytes())
        mapping[code] = name
    (output / "blind-key.json").write_text(json.dumps(mapping, indent=2)+"\n", encoding="utf-8")
    return {"window_s": 1.5, "target_rms": float(target),
            "gain_db": {name: float(20*np.log10(target/value)) for name, value in rms.items()}}


def plot_energy(output, cases, states, state_pair):
    fig, axes = plt.subplots(4, 1, figsize=(9, 10), sharex=True)
    labels = (("analytic", "Equal frequency and loss"), ("early", "Coupling at 0.20 s"),
              ("late", "Coupling at 0.45 s"))
    for ax, (key, title) in zip(axes, labels):
        case = cases[key]
        t = grid(case)
        powers = energy(states[key])
        ax.plot(t, powers[:, 0], label="Mode A", color="#2454a6")
        ax.plot(t, powers[:, 1], label="Mode B", color="#ad3d29")
        ax.plot(t, powers.sum(axis=1), "--", color="#414955", label="Total")
        g = case["coupling"]
        if g["duration_s"] > 0:
            ax.axvspan(g["start_s"], g["start_s"] + g["duration_s"], color="#b9cbdc", alpha=.5)
        ax.set(ylabel="Normalized energy", title=title, ylim=(0, 1.04))
        ax.grid(alpha=.2)
    axes[0].legend(loc="upper right", ncols=3)
    control = axes[-1]
    for name, label, color in zip(state_pair, ("A only", "A and B"), ("#2454a6", "#ad3d29")):
        powers = energy(states[name])
        control.plot(grid(cases[name]), powers[:, 1] / powers.sum(axis=1), label=label, color=color)
    g = cases[state_pair[0]]["coupling"]
    control.axvspan(g["start_s"], g["start_s"] + g["duration_s"], color="#b9cbdc", alpha=.5)
    control.set(title="Same total energy and gesture, different starting state",
                ylabel="B / total energy", ylim=(0, 1.04), xlabel="Time (s)")
    control.grid(alpha=.2)
    control.legend(loc="upper right")
    fig.tight_layout()
    fig.savefig(output / "energy.png", dpi=170)
    plt.close(fig)


def git(*args):
    return subprocess.check_output(["git", *args], cwd=REPO, text=True, encoding="utf-8").strip()


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("output", type=Path)
    p.add_argument("--cpp", type=Path, required=True)
    p.add_argument("--host", type=Path, required=True)
    p.add_argument("--matlab", default="matlab")
    p.add_argument("--reference", type=Path, default=REFERENCE)
    args = p.parse_args()
    output = args.output.resolve()
    baseline = args.reference.resolve()
    if module_hash(baseline) != REFERENCE_HASH:
        raise ValueError("Expected the frozen 0.6.24 VST3 reference")
    output.mkdir(parents=True, exist_ok=False)
    manifest_path = output / "experiment.json"
    manifest_path.write_bytes((HERE / "coupled_modes.json").read_bytes())
    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    cases = {case["id"]: case for case in manifest["cases"]}
    if len(cases) != len(manifest["cases"]):
        raise ValueError("Duplicate case ID")
    (output / "scipy").mkdir()
    matlab_dir, cpp_dir = output / "matlab", output / "cpp"

    def literal(path):
        return "'" + str(path).replace("'", "''") + "'"

    evidence_inputs = (manifest_path, args.cpp, args.host, HERE / "run.py",
                       HERE / "coupled_modes.cpp", HERE / "coupled_modes_reference.m",
                       HERE.parent / "single_engine_morph.py",
                       HERE.parent / "master_spark_0624_parameters.json")
    hashes = {path.name: sha256(path) for path in evidence_inputs}
    revision = git("rev-parse", "HEAD")
    worktree = git("status", "--short", "--untracked-files=all").splitlines()
    with (output / "matlab.log").open("w", encoding="utf-8") as log:
        subprocess.run([args.matlab, "-batch",
                        f"addpath({literal(HERE)}); coupled_modes_reference({literal(manifest_path)}, {literal(matlab_dir)})"],
                       cwd=REPO, stdout=log, stderr=subprocess.STDOUT, check=True)
    subprocess.run([str(args.cpp.resolve()), str(manifest_path), str(cpp_dir)], check=True)

    report = {"git_head": revision, "worktree_status": worktree, "hashes": hashes,
              "reference_vst3_sha256": REFERENCE_HASH,
              "tools": {"matlab": (matlab_dir/"version.txt").read_text(encoding="utf-8").strip(),
                        "python": platform.python_version(), "numpy": np.__version__, "scipy": scipy.__version__},
              "cases": {}}
    states = {}
    for name, case in cases.items():
        continuous = scipy_solution(case, manifest["carrier_hz"])
        save_trace(output / "scipy" / f"{name}.f64", continuous)
        count = len(continuous)
        matlab = trace(matlab_dir / f"{name}.ode.f64", count)
        split = trace(matlab_dir / f"{name}.split.f64", count)
        native = trace(cpp_dir / f"{name}.f64", count)
        states[name] = native
        total = energy(native).sum(axis=1)
        timings = np.loadtxt(cpp_dir / f"{name}.timing.csv", skiprows=1)
        report["cases"][name] = {
            "matlab_vs_scipy_max_state_error": float(np.max(np.abs(matlab-continuous))),
            "cpp_vs_matlab_discrete_max_state_error": float(np.max(np.abs(native-split))),
            "cpp_vs_continuous_max_state_error": float(np.max(np.abs(native-continuous))),
            "max_positive_energy_step": float(max(0, np.max(np.diff(total)))),
            "peak_mode_b_energy": float(np.max(energy(native)[:, 1])),
            "offline_median_ns_per_sample": float(np.median(timings[1:])/(count-1)),
        }

    case = cases["analytic"]
    t = grid(case)
    expected = np.exp(-2*np.log(1000)*t/3) * np.sin(2*np.pi*t)**2
    analytic_error = float(np.max(np.abs(energy(states["analytic"])[:, 1] - expected)))
    report["analytic"] = {"max_b_energy_error": analytic_error,
                          "b_energy_at_250ms": float(energy(states["analytic"])[case["sample_rate"]//4,1])}
    report["calibration"] = calibration = oscillator_calibration(
        cases["uncoupled"], states["uncoupled"], manifest["carrier_hz"])
    errors = [report["cases"][f"convergence_{rate}"]["cpp_vs_continuous_max_state_error"]
              for rate in (12000, 24000, 48000)]
    orders = [float(np.log2(a/b)) for a, b in zip(errors, errors[1:])]
    report["convergence"] = {"state_errors": errors, "orders": orders}
    first, second = manifest["state_pair"]
    rate = cases[first]["sample_rate"]
    onset = round(rate * cases[first]["coupling"]["start_s"])
    a, b = energy(states[first]), energy(states[second])
    before = float(abs(a[onset].sum() - b[onset].sum()))
    shares = np.abs(a[onset:, 1] / a[onset:].sum(axis=1)
                    - b[onset:, 1] / b[onset:].sum(axis=1))
    share_difference = float(np.max(shares))
    report["state_control"] = {"energy_difference_at_gesture": before,
                               "max_b_fraction_difference": share_difference}

    descriptors = json.loads((HERE.parent / "master_spark_0624_parameters.json").read_text(encoding="utf-8"))
    host = render(args.host.resolve(), baseline, descriptors, [manifest["host"]], output / "vst3")
    rate, dry = wavfile.read(output / "vst3/dry_impulse-input.wav")
    output_rate, received = wavfile.read(output / "vst3/dry_impulse.wav")
    aligned = rate == output_rate and np.array_equal(dry, received)
    report["host_calibration"] = {"bit_exact": aligned, "sample_rate_hz": rate,
                                  "reported_latency_samples": host[0]["latency"]}
    report["listening"] = make_listening(output, cases, states, manifest)
    plot_energy(output, cases, states, manifest["state_pair"])
    report["gates"] = {
        "independent_continuous": all(row["matlab_vs_scipy_max_state_error"] < 5e-9
                                      for row in report["cases"].values()),
        "independent_discrete": all(row["cpp_vs_matlab_discrete_max_state_error"] < 1e-9
                                    for row in report["cases"].values()),
        "unforced_energy": all(row["max_positive_energy_step"] < 1e-12
                               for row in report["cases"].values()),
        "closed_form": analytic_error < 1e-9,
        "measurement": abs(calibration["frequency_hz"]-220) < .005
                       and abs(calibration["t60_s"]-3) < .001
                       and calibration["initial_a_energy"] == 1 and calibration["initial_b_energy"] == 0,
        "step_convergence": all(order >= 1.85 for order in orders),
        "state_control": before < 1e-9 and share_difference >= .10,
        "vst3_alignment": aligned and host[0]["latency"] == 0,
    }
    if any(sha256(path) != hashes[path.name] for path in evidence_inputs):
        raise RuntimeError("An evidence input changed during the run")
    (output / "summary.json").write_text(json.dumps(report, indent=2, allow_nan=False)+"\n", encoding="utf-8")
    for label, passed in report["gates"].items():
        print(f"{label}: {'PASS' if passed else 'FAIL'}", flush=True)
    return 0 if all(report["gates"].values()) else 1


if __name__ == "__main__":
    raise SystemExit(main())
