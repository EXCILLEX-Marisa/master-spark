"""Offline verification and synthetic identification of g(E)."""
import argparse
import json
from pathlib import Path
import platform
import subprocess

import numpy as np
from scipy.integrate import solve_ivp
from scipy.optimize import least_squares
from scipy.io import wavfile
import scipy
from run import HERE, REPO, energy, plt, save_trace, sha256, trace


def solve(case, t, carrier):
    diag = -np.log(1000) / np.array(case["t60_s"]) - 2j*np.pi*(
        np.array(case["frequencies_hz"]) - carrier)

    def rhs(_, state):
        stored = np.vdot(state, state).real
        g = 2j*np.pi * (case["g0_hz"] + case["delta_hz"] * stored / (stored + case["es"]))
        return diag * state - g * state[::-1]

    def segment(times, state):
        solved = solve_ivp(rhs, (times[0], times[-1]), state, t_eval=times, method="DOP853",
                           max_step=.0025, rtol=1e-11, atol=1e-13)
        if not solved.success:
            raise RuntimeError(solved.message)
        return solved.y.T

    start = np.array(case["initial_amplitude"], dtype=complex)
    event = case["kick_sample"]
    if event < 0:
        return segment(t, start)
    before = segment(t[:event+1], start)
    after = segment(t[event:], before[-1] + case["kick_amplitude"])
    return np.vstack((before[:-1], after))


def analytical_b(t, initial_energy, gamma, params):
    base, change, scale = params
    ratio = (initial_energy+scale)/(initial_energy*np.exp(-2*gamma*t)+scale)
    angle = 2*np.pi*(base*t + change*np.log(ratio)/(2*gamma))
    return np.exp(-2*gamma*t) * np.sin(angle)**2


def identify(t, training, gamma):
    def residual(log_parameters):
        params = np.exp(log_parameters)
        return np.concatenate([analytical_b(t, initial, gamma, params)-target
                               for initial, target in training])

    fits = [least_squares(residual, np.log(guess),
                          bounds=(np.log([.1,.1,.01]), np.log([5,6,5])),
                          ftol=1e-11, xtol=1e-11, gtol=1e-11)
            for guess in ([.6,1,.12], [1.4,2,.4], [2,1.5,.8], [1,4,.6])]
    best = min(fits, key=lambda row: row.cost)
    if not best.success:
        raise RuntimeError(best.message)

    def fixed_residual(value):
        predicted = analytical_b(t, 1, gamma, [value[0],0,1])
        return np.concatenate([predicted-target for _, target in training])

    fixed = min([least_squares(fixed_residual, [f], bounds=([.1],[6]))
                 for f in (.5,1,2,3,4,5)], key=lambda row: row.cost)
    if not fixed.success:
        raise RuntimeError(fixed.message)
    return np.exp(best.x), float(fixed.x[0]), float(np.linalg.cond(best.jac))


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("output", type=Path)
    p.add_argument("--matlab", default="matlab")
    args = p.parse_args()
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=False)
    paths = [HERE / name for name in ("energy_coupling.json", "energy_coupling.py",
                                     "energy_coupling_reference.m", "run.py")]
    hashes = {path.name: sha256(path) for path in paths}
    manifest_path = output / "experiment.json"
    manifest_path.write_bytes(paths[0].read_bytes())
    m = json.loads(manifest_path.read_text(encoding="utf-8"))
    rate, carrier = m["sample_rate"], m["carrier_hz"]
    t = np.arange(round(rate*m["duration_s"])+1)/rate
    matlab = output / "matlab"
    native = output / "scipy"
    native.mkdir()
    literal = lambda path: "'" + str(path).replace("'", "''") + "'"
    with (output / "matlab.log").open("w", encoding="utf-8") as log:
        subprocess.run([args.matlab, "-batch", f"addpath({literal(HERE)}); "
                        f"energy_coupling_reference({literal(manifest_path)}, {literal(matlab)})"],
                       cwd=REPO, stdout=log, stderr=subprocess.STDOUT, check=True)

    training, holdout, stress = [], {}, {}
    sample = np.linspace(0, len(t)-1, 241, dtype=int)
    rng = np.random.default_rng(m["seed"])
    observed = {"sample": sample.tolist(), "targets": {}}
    summary = {"hashes": hashes, "matlab": (matlab/"version.txt").read_text(encoding="utf-8").strip(),
               "python": platform.python_version(), "numpy": np.__version__, "scipy": scipy.__version__,
               "data_class": "synthetic internal state", "cases": {}}
    for c in m["cases"]:
        name, role = c["id"], c["role"]
        z = solve(c,t,carrier)
        save_trace(native/f"{name}.f64",z)
        ref = trace(matlab/f"{name}.f64",len(t))
        energy_ref = energy(ref)
        total = energy(z).sum(axis=1)
        changes = np.diff(total)
        if c["kick_sample"] >= 0:
            changes[c["kick_sample"]-1] = 0
        initial = c["initial_amplitude"][0]**2
        gamma = np.log(1000)/c["t60_s"][0]
        absolute = energy_ref[:,1]/initial
        row = dict(max_independent_state_error=float(np.max(np.abs(ref-z))),
                   max_unforced_energy_increase=float(max(0,np.max(changes))))
        if role in ("train","holdout","limit"):
            expected = analytical_b(t,initial,gamma,[c["g0_hz"],c["delta_hz"],c["es"]])
            row["max_analytic_b_error"] = float(np.max(np.abs(expected-absolute)))
        if role == "train":
            noisy = absolute[sample]+rng.normal(0,m["training_noise_sigma"],len(sample))
            training.append((initial,noisy))
            observed["targets"][name] = noisy.tolist()
        elif role == "holdout":
            holdout[name] = (initial,absolute)
            pcm = np.real(z.sum(axis=1)*np.exp(-2j*np.pi*carrier*t))[:-1]
            wavfile.write(output/f"{name}.wav",rate,pcm.astype(np.float32))
        if role == "stress":
            stress[name] = (c, absolute)
        summary["cases"][name] = row

    (output/"synthetic-training.json").write_text(json.dumps(observed)+"\n",encoding="utf-8")
    gamma = np.log(1000)/3
    params, fixed, condition = identify(t[sample],training,gamma)
    summary["frozen_fit"] = dict(g0_hz=float(params[0]),delta_hz=float(params[1]),
                                 es=float(params[2]),fixed_coupling_hz=fixed,jacobian_condition=condition)
    def first_peak(x):
        slopes = np.diff(x)
        peak = np.flatnonzero((slopes[:-1] > 0) & (slopes[1:] <= 0))
        return float(t[peak[0]+1])

    summary["holdout"] = {}
    fig, axes = plt.subplots(len(holdout), 1, figsize=(9, 9), sharex=True, sharey=True)
    for ax, (name, (initial, target)) in zip(axes, holdout.items()):
        dynamic = analytical_b(t,initial,gamma,params)
        constant = analytical_b(t,initial,gamma,[fixed,0,1])
        rms = lambda x: float(np.sqrt(np.mean((x-target)**2)))
        rms_dynamic, rms_constant = rms(dynamic),rms(constant)
        peak_t = first_peak(target)
        summary["holdout"][name] = dict(dynamic_rmse=rms_dynamic,fixed_rmse=rms_constant,
                                        ratio=rms_dynamic/rms_constant,
                                        reference_first_peak_s=peak_t,
                                        dynamic_first_peak_error_s=abs(first_peak(dynamic)-peak_t),
                                        fixed_first_peak_error_s=abs(first_peak(constant)-peak_t))
        ax.plot(t, target, color="#444b58", label="MATLAB reference")
        ax.plot(t, dynamic, "--", color="#2454a6", label="Frozen energy law")
        ax.plot(t, constant, ":", color="#ad3d29", label="Frozen constant g")
        ax.set(title=f"Holdout with initial amplitude {np.sqrt(initial):.2f}",
               ylabel="B / initial energy")
        ax.grid(alpha=.2)
    axes[0].legend(ncols=3)
    axes[-1].set_xlabel("Time (s)")
    fig.tight_layout()
    fig.savefig(output/"holdout-energy.png",dpi=170)
    plt.close(fig)
    summary["stress_holdout"] = {}
    for name, (case, target) in stress.items():
        initial = case["initial_amplitude"][0]**2
        dynamic = energy(solve({**case, "g0_hz": params[0], "delta_hz": params[1],
                                "es": params[2]}, t, carrier))[:,1]/initial
        constant = energy(solve({**case, "g0_hz": fixed, "delta_hz": 0}, t, carrier))[:,1]/initial
        a = float(np.sqrt(np.mean((dynamic-target)**2)))
        b = float(np.sqrt(np.mean((constant-target)**2)))
        summary["stress_holdout"][name] = {"dynamic_rmse": a, "fixed_rmse": b, "ratio": a/b}
    summary["gates"] = {
        "independent_states": all(row["max_independent_state_error"] < 5e-9
                                  for row in summary["cases"].values()),
        "energy": all(row["max_unforced_energy_increase"] < 1e-11 for row in summary["cases"].values()),
        "analytic": all(row.get("max_analytic_b_error",0) < 1e-9 for row in summary["cases"].values()),
        "synthetic_holdout": all(row["ratio"] < .05 and row["dynamic_first_peak_error_s"] < .001
                                 for row in summary["holdout"].values()),
        "synthetic_stress_holdout": all(row["ratio"] < .05
                                        for row in summary["stress_holdout"].values()),
    }
    if any(sha256(path) != hashes[path.name] for path in paths):
        raise RuntimeError("Research inputs changed during the run")
    (output/"summary.json").write_text(json.dumps(summary,indent=2,allow_nan=False)+"\n",encoding="utf-8")
    for name, passed in summary["gates"].items():
        print(f"{name}: {'PASS' if passed else 'FAIL'}",flush=True)
    return 0 if all(summary["gates"].values()) else 1


if __name__ == "__main__":
    raise SystemExit(main())
