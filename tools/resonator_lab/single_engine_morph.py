"""Compare a single-engine candidate with the installed 0.6.24 VST3.

Run without concurrent builds or validators. Each capture goes into a new
directory. The diagnostic process and its children share one logical CPU.
"""
import argparse
import ctypes
from ctypes import wintypes
import hashlib
import json
from pathlib import Path
import subprocess

import numpy as np
from scipy.io import wavfile

REFERENCE = Path("C:/Program Files/Common Files/VST3/EXCILLEX/MASTER SPARK.vst3")
REFERENCE_HASH = "62461e292ac2a72097379e2f3140a606329da667004c8b4bf7f211f670a91048"
RATE = 48000
BLOCK = 128
OWNER = {'blend': 0,
 'mix': 1,
 'outputDb': -5.9,
 'reso_scMode': 2,
 'reso_chordTable': 4,
 'reso_c1On': 1,
 'reso_c2On': 1,
 'reso_c3On': 1,
 'reso_c4On': 1,
 'reso_c5On': 1,
 'reso_c6On': 1,
 'reso_c1Freq': 130.81,
 'reso_c2Freq': 164.81,
 'reso_c3Freq': 196.0,
 'reso_c4Freq': 246.94,
 'reso_c5Freq': 293.66,
 'reso_c6Freq': 369.99,
 'reso_c1Fb': 0.97,
 'reso_c2Fb': 0.97,
 'reso_c3Fb': 0.97,
 'reso_c4Fb': 0.97,
 'reso_c5Fb': 0.97,
 'reso_c6Fb': 0.97,
 'reso_c1Damp': 11190,
 'reso_c2Damp': 11190,
 'reso_c3Damp': 11190,
 'reso_c4Damp': 11190,
 'reso_c5Damp': 11190,
 'reso_c6Damp': 11190,
 'reso_exciteAir': 0.7,
 'reso_stringLoop': 1,
 'reso_buzz': 0.87,
 'reso_evenLevel': 0.52,
 'reso_shimmer': 1.0,
 'reso_softness': 0.0}


def module_hash(bundle):
    binary = bundle / "Contents/x86_64-win/MASTER SPARK.vst3"
    return hashlib.sha256(binary.read_bytes()).hexdigest()


def pin():
    kernel = ctypes.WinDLL("kernel32", use_last_error=True)
    kernel.GetCurrentProcess.restype = wintypes.HANDLE
    kernel.GetProcessAffinityMask.argtypes = [wintypes.HANDLE,
        ctypes.POINTER(ctypes.c_size_t), ctypes.POINTER(ctypes.c_size_t)]
    kernel.SetProcessAffinityMask.argtypes = [wintypes.HANDLE, ctypes.c_size_t]
    handle = kernel.GetCurrentProcess()
    allowed = ctypes.c_size_t()
    system = ctypes.c_size_t()
    if not kernel.GetProcessAffinityMask(handle, ctypes.byref(allowed), ctypes.byref(system)):
        raise ctypes.WinError(ctypes.get_last_error())
    # Prefer a nonzero logical CPU when possible.
    available = (allowed.value & ~1) or allowed.value
    chosen = available & -available
    if not kernel.SetProcessAffinityMask(handle, chosen):
        raise ctypes.WinError(ctypes.get_last_error())
    return chosen


def job(name, params, stimulus="music", seconds=6, **kwargs):
    return dict(id=name, parameters=params, rate=RATE, block=BLOCK, prepare=BLOCK,
                seconds=seconds, stimulus=stimulus, seed=20261020, **kwargs)


def performance_jobs():
    jobs = [job(f"s{soft}_m{index}", {**OWNER, "reso_softness": soft,
                "reso_combMode": mode}) for soft in (0, 1)
            for index, mode in enumerate((0, 0.5, 1, 1.5, 2))]
    jobs.append(job("default", {"blend": 0, "mix": 1}))
    jobs.append(job("fast_morph", OWNER, actions=[
        {"sample": RATE // 2 + i * 5 * BLOCK,
         "parameters": {"reso_combMode": (2, 0, 1, 1.5)[i % 4]}}
        for i in range(200)]))
    return jobs


def audio_jobs():
    single = {"blend": 0, "mix": 1, "reso_c1Freq": 261.63, "reso_c1Fb": 0.985,
              "reso_c1Damp": 11190, "reso_scMode": 0, "reso_c1On": 1,
              **{f"reso_c{i}On": 0 for i in range(2, 7)}}
    jobs = [job(f"anchor_{mode}", {**single, "reso_combMode": mode}, "impulse", 5)
            for mode in range(3)]
    slow = [{"sample": RATE // 5 + i * 1024,
             "parameters": {"reso_combMode": i / 24}} for i in range(49)]
    fast = [{"sample": RATE // 5 + i * 1024,
             "parameters": {"reso_combMode": mode}}
            for i, mode in enumerate((2, 0, 2, 0.5, 1.5, 1, 0))]
    long_tail = {**single, "reso_c1Fb": 0.99}
    jobs += [job("slow_tail", long_tail, "impulse", 4, actions=slow),
             job("fast_tail", long_tail, "impulse", 4, actions=fast),
             job("kick_morph", OWNER, "drums", 4, actions=slow),
             job("pad_morph", OWNER, "music", 4, actions=slow)]
    shimmer = {"reso_shimmer": 0, "reso_outputPosition": .35}
    moves = [
        {"sample": RATE * i // 4, "parameters": params}
        for i, params in enumerate((
            {"reso_shimmer": .5}, {"reso_shimmer": 1, "reso_outputPosition": 1},
            {"reso_shimmer": 0}, {"reso_buzz": 0},
            {"reso_buzz": .87, "reso_outputPosition": .14},
        ), 1)
    ]
    jobs.append(job("buzz_tap_automation", {**OWNER, **shimmer}, "music", 4, actions=moves))
    return jobs


def render(host, bundle, descriptors, jobs, output):
    manifest = output.with_suffix(".json")
    manifest.write_text(json.dumps(dict(plugin=str(bundle), descriptors=descriptors,
                                       jobs=jobs), indent=2), encoding="utf-8")
    with output.with_suffix(".log").open("w", encoding="utf-8") as log:
        subprocess.run([str(host), "--lab", str(manifest), str(output)],
                       stdout=log, stderr=subprocess.STDOUT, check=True)
    return json.loads((output / "renders.json").read_text(encoding="utf-8-sig"))


def timing(rows):
    result = {}
    for row in rows:
        samples = row["callbackMs"]
        active = samples[round(0.5 * RATE / BLOCK):round(3.5 * RATE / BLOCK)]
        result[row["job"]["id"]] = {
            "median_ms": float(np.median(active)), "p99_ms": float(np.percentile(active, 99))}
    return result


def anchor(path):
    rate, audio = wavfile.read(path)
    x = audio[:, 0].astype(np.float64)
    window = x[round(.02 * rate):round(1.02 * rate)]
    spectrum = np.abs(np.fft.rfft(window * np.hanning(len(window)), n=2**18))
    resolution = rate / (2**18)

    def peak(near, span):
        start = int((near - span) / resolution)
        end = int((near + span) / resolution) + 1
        i = start + int(np.argmax(spectrum[start:end]))
        a, b, c = np.log(np.maximum(spectrum[i-1:i+2], 1e-24))
        offset = .5 * (a - c) / (a - 2*b + c) if a - 2*b + c else 0
        return (float((i + offset) * resolution), float(20*np.log10(max(spectrum[i], 1e-24))))

    fundamental, level = peak(261.63, 12)
    hop = round(.025 * rate)
    t = np.arange(hop) / rate
    demodulator = np.exp(-2j * np.pi * fundamental * t) * np.hanning(hop)
    amplitudes = np.abs(x[:len(x)//hop*hop].reshape(-1, hop) @ demodulator)
    db = 20*np.log10(np.maximum(amplitudes, 1e-24) / max(np.max(amplitudes), 1e-24))
    selected = (db < -5) & (db > -35) & (np.arange(len(db)) > int(np.argmax(amplitudes)))
    decay = (float(-60.0 / np.polyfit(np.arange(len(db))[selected] * hop / rate,
                                      db[selected], 1)[0])
             if np.count_nonzero(selected) >= 4 else None)
    partials = [peak(harmonic * fundamental, max(14, harmonic * 6)) for harmonic in range(2, 7)]
    return {"f0_hz": fundamental, "t60_s": decay,
            "partials_hz": [value[0] for value in partials],
            "partials_db_relative_f0": [value[1] - level for value in partials]}


def write_listening_pair(source_a, source_b, output, name):
    rate_a, a = wavfile.read(source_a)
    rate_b, b = wavfile.read(source_b)
    if rate_a != rate_b or a.shape != b.shape:
        raise ValueError(f"Different audio dimensions for {name}")
    levels = [float(np.sqrt(np.mean(signal.astype(np.float64)**2))) for signal in (a, b)]
    if min(levels) <= 0:
        raise ValueError(f"Cannot match a silent listening pair for {name}")
    normalized_peaks = [float(np.max(np.abs(signal))) / level
                        for signal, level in zip((a, b), levels)]
    target = min(.08, .90 / max(normalized_peaks))
    for key, signal, level in zip(("reference", "candidate"), (a, b), levels):
        wavfile.write(output / f"{name}-{key}.wav", rate_a,
                      (signal * (target / level)).astype(np.float32))
    return {"reference_gain_db": float(20*np.log10(target/levels[0])),
            "candidate_gain_db": float(20*np.log10(target/levels[1]))}



def profile(host, bundle, descriptors, output, mask):
    variants = {
        "owner": {},
        "no_buzz": {"reso_buzz": 0},
        "no_even": {"reso_evenLevel": 0},
        "no_shimmer": {"reso_shimmer": 0},
        "no_air": {"reso_exciteAir": 0},
        "string_loop_off": {"reso_stringLoop": 0},
        "linear_softness": {"reso_softness": 1},
    }
    jobs = [job(f"m{mode}_{label}", {**OWNER, "reso_combMode": mode, **settings})
            for mode in (0, 1, 2) for label, settings in variants.items()]
    rounds = [
        timing(render(host, bundle, descriptors, order, output / f"profile-{index}"))
        for index, order in enumerate((jobs, list(reversed(jobs)), list(reversed(jobs)), jobs))
    ]
    measurements = {}
    for item in jobs:
        name = item["id"]
        anchor_name = name.split("_", 1)[0] + "_owner"
        times = [row[name]["median_ms"] for row in rounds]
        paired = [elapsed / row[anchor_name]["median_ms"] for elapsed, row in zip(times, rounds)]
        ratio = float(np.median(paired))
        measurements[name] = {"median_ms": float(np.median(times)), "owner_ratio": ratio}
        print(f"{name:22} {measurements[name]['median_ms']:.4f} ms ({ratio:.3f}x)", flush=True)
    return {"affinity_mask": mask, "candidate_sha256": module_hash(bundle),
            "method": "same-binary feature ablation with forward/reverse order",
            "measurements": measurements, "rounds": rounds}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("host", type=Path)
    parser.add_argument("candidate", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--reference", type=Path, default=REFERENCE)
    parser.add_argument("--against-previous", action="store_true",
                       help="use a previous measured candidate as A for an exact DSP regression")
    parser.add_argument("--previous-sha256", help="pin an alternate experimental A binary")
    group = parser.add_mutually_exclusive_group()
    group.add_argument("--quick", action="store_true")
    group.add_argument("--profile", action="store_true",
                       help="profile feature costs at the three candidate endpoints")
    args = parser.parse_args()
    if args.previous_sha256 and not args.against_previous:
        parser.error("--previous-sha256 requires --against-previous")
    if args.against_previous and (args.profile or args.quick):
        parser.error("--against-previous requires the full paired and audio run")
    if not args.profile:
        reference_hash = module_hash(args.reference)
        expected = REFERENCE_HASH
        if args.against_previous:
            baseline = Path(__file__).resolve().parents[2] / "docs/resochord_single_engine_measurements.json"
            expected = (args.previous_sha256 or
                        json.loads(baseline.read_text(encoding="utf-8"))["candidate_sha256"]).lower()
        if reference_hash != expected:
            raise RuntimeError("The selected frozen reference binary hash differs")
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=False)
    mask = pin()
    descriptors = json.loads(Path(__file__).with_name("master_spark_0624_parameters.json")
                             .read_text(encoding="utf-8"))
    if args.profile:
        summary = profile(args.host.resolve(), args.candidate.resolve(), descriptors, output, mask)
        (output / "summary.json").write_text(json.dumps(summary, indent=2), encoding="utf-8")
        return
    jobs = performance_jobs()
    captures = {"A": [], "B": []}
    for index, key in enumerate("AB" if args.quick else "ABBAABBA"):
        bundle = args.reference if key == "A" else args.candidate
        order = jobs if index % 4 < 2 else list(reversed(jobs))
        captures[key].append(timing(render(args.host.resolve(), bundle.resolve(),
            descriptors, order, output / f"{index:02d}-{key}")))
    comparison = {}
    for item in jobs:
        name = item["id"]
        stats = {key: {metric: float(np.median([round_[name][metric] for round_ in rounds]))
                       for metric in ("median_ms", "p99_ms")} for key, rounds in captures.items()}
        ratio = stats["B"]["median_ms"] / stats["A"]["median_ms"]
        comparison[name] = {**stats, "ratio": ratio}
        print(f"{name:12} {stats['A']['median_ms']:.4f} -> {stats['B']['median_ms']:.4f} ms ({ratio:.3f}x)", flush=True)
    summary = dict(affinity_mask=mask, reference_sha256=reference_hash,
                   candidate_sha256=module_hash(args.candidate), quick=args.quick,
                   timing=comparison, rounds=captures,
                   cpu_gate_pass=(None if args.against_previous else
                                  all(comparison[item["id"]]["ratio"] <= .5
                                      for item in jobs[:10])))
    if not args.quick:
        for key, bundle in (("reference", args.reference), ("candidate", args.candidate)):
            render(args.host.resolve(), bundle.resolve(), descriptors, audio_jobs(), output / key)
        anchors = {}
        for mode in range(3):
            expected, actual = [anchor(output / key / f"anchor_{mode}.wav")
                                for key in ("reference", "candidate")]
            cents = float(1200 * np.log2(actual["f0_hz"] / expected["f0_hz"]))
            decay_ratio = (actual["t60_s"] / expected["t60_s"]
                           if actual["t60_s"] and expected["t60_s"] else None)
            anchors[str(mode)] = dict(reference=expected, candidate=actual,
                                      cents=cents, t60_ratio=decay_ratio,
                                      pass_limits=abs(cents) <= 5 and decay_ratio is not None
                                      and .8 <= decay_ratio <= 1.2)
        summary["anchors"] = anchors
        if args.against_previous:
            # The timing runs already render the six-string owner positions
            # and Model automation. The audio pass adds anchors and transients.
            comparisons = [
                (name["id"], output / "00-A", output / "01-B") for name in jobs
            ] + [
                (name["id"], output / "reference", output / "candidate") for name in audio_jobs()
            ]
            exact = {}
            for name, left, right in comparisons:
                rate_a, a = wavfile.read(left / f"{name}.wav")
                rate_b, b = wavfile.read(right / f"{name}.wav")
                exact[name] = bool(rate_a == rate_b and a.dtype == b.dtype
                                   and a.shape == b.shape and a.tobytes() == b.tobytes())
            summary["bit_exact_audio"] = exact
        listening = output / "listening"
        listening.mkdir()
        matches = {}
        for name in ("slow_tail", "fast_tail", "kick_morph", "pad_morph"):
            matches[name] = write_listening_pair(output / "reference" / f"{name}.wav",
                                                 output / "candidate" / f"{name}.wav",
                                                 listening, name)
        for name in ("s0_m1", "s0_m3", "s1_m1", "s1_m3"):
            matches[name] = write_listening_pair(output / "00-A" / f"{name}.wav",
                                                 output / "01-B" / f"{name}.wav",
                                                 listening, name)
        summary["listening_rms_match"] = matches
    (output / "summary.json").write_text(json.dumps(summary, indent=2), encoding="utf-8")
    return 1 if args.against_previous and not all(summary["bit_exact_audio"].values()) else 0


if __name__ == "__main__":
    raise SystemExit(main())
