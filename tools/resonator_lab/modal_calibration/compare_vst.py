import argparse
import hashlib
import json
from pathlib import Path

import numpy as np
from scipy.io import wavfile

from tools.resonator_lab.single_engine_morph import job, render


def cases():
    common = {
        "blend": 1.0, "mix": 1.0, "modal_freq": 220.0, "modal_decay": 1.75,
        "modal_bright": 0.83, "modal_inharm": 0.87, "modal_scMode": 1,
        "modal_excFiltMode": 1, "modal_excFiltCut": 3900, "modal_harmonics": 0.21,
    }
    for mode, name in enumerate(("modal", "strings", "grid")):
        settings = {**common, "modal_subMode": mode, "modal_pipe": mode == 1, "modal_hitY": 0.42}
        yield job(f"{name}_impulse", settings, "impulse", 1, level=0.3)
        yield job(f"{name}_freeze", settings, "music", 1, level=0.3, rightDelaySamples=19, actions=[
            {"sample": 12000, "parameters": {"modal_freeze": 1}},
            {"sample": 24000, "parameters": {"modal_freeze": 0}},
            {"sample": 36000, "roundtrip": True},
        ])
    yield job("host_model_automation", common, "music", 1, level=0.3, actions=[
        {"sample": sample, "parameters": {"modal_subMode": mode}}
        for sample, mode in [(12000, 1), (24000, 2), (36000, 0)]
    ])


def module_digest(bundle):
    module = bundle / "Contents" / "x86_64-win" / bundle.name
    return hashlib.sha256(module.read_bytes()).hexdigest()


def main():
    parser = argparse.ArgumentParser(description="Compare modal playback across two Windows VST3 builds.")
    parser.add_argument("--host", required=True, type=Path)
    parser.add_argument("--reference", required=True, type=Path)
    parser.add_argument("--candidate", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    args = parser.parse_args()
    output = args.output.resolve()
    output.mkdir(parents=True)
    metadata = Path(__file__).resolve().parent.parent / "master_spark_0624_parameters.json"
    descriptors = json.loads(metadata.read_text(encoding="utf-8-sig"))
    jobs = list(cases())
    left, right = output / "reference", output / "candidate"
    render(args.host.resolve(), args.reference.resolve(), descriptors, jobs, left)
    render(args.host.resolve(), args.candidate.resolve(), descriptors, jobs, right)
    results = []
    for case in jobs:
        name = case["id"]
        file = f"{name}.wav"
        ra, a = wavfile.read(left / file)
        rb, b = wavfile.read(right / file)
        same_shape = a.shape == b.shape and a.dtype == b.dtype
        stimulus_identical = (left / f"{name}-input.wav").read_bytes() == (right / f"{name}-input.wav").read_bytes()
        results.append({
            "id": name, "rate": ra, "sample_values": a.size, "nonzero": bool(np.any(a)),
            "stimulus_identical": stimulus_identical,
            "max_abs_difference": float(np.max(np.abs(a - b))) if same_shape else None,
            "bit_identical": stimulus_identical and ra == rb and same_shape and a.tobytes() == b.tobytes(),
        })
    passed = all(row["bit_identical"] and row["nonzero"] for row in results)
    report = {"passed": passed, "reference_sha256": module_digest(args.reference),
              "candidate_sha256": module_digest(args.candidate), "results": results}
    (output / "compatibility.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(f"{sum(row['bit_identical'] for row in results)}/{len(results)} VST3 renders bit-identical")
    return 0 if passed else 1


if __name__ == "__main__":
    raise SystemExit(main())
