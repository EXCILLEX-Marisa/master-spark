import argparse
import csv
import hashlib
import json
from pathlib import Path
import sys

import numpy as np
import scipy
from scipy.io import wavfile
from scipy.signal import lfilter


def measure(audio, rate):
    # Skip the driven samples and start the RMS fit on a fixed time interval.
    begin, end = round(0.1 * rate), round(3.8 * rate)
    segment = audio[begin:end]
    crossings = np.flatnonzero((segment[:-1] <= 0) & (segment[1:] > 0))
    fractions = -segment[crossings] / (segment[crossings + 1] - segment[crossings])
    time = (crossings + fractions) / rate
    cycles = np.arange(len(time))
    hz = 1 / np.polyfit(cycles, time, 1)[0]

    # Use windows bounded by crossings, so each RMS estimate spans full cycles.
    edge = crossings[::22]
    rms = np.array([np.sqrt(np.mean(segment[a:b] ** 2)) for a, b in zip(edge, edge[1:])])
    midpoints = (edge[:-1] + edge[1:]) / (2 * rate)
    slope = np.polyfit(midpoints, 20 * np.log10(rms), 1)[0]
    return float(hz), float(-60 / slope)


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def run(directory):
    with (directory / "matlab-poles.csv").open(newline="", encoding="utf-8-sig") as handle:
        matlab = {(int(row["rate"]), row["method"]): row for row in csv.DictReader(handle)}
    results = []
    hashes = {name: digest(directory / name) for name in ("coefficients.csv", "matlab-poles.csv")}
    with (directory / "coefficients.csv").open(newline="", encoding="utf-8") as handle:
        coefficients = [{key: float(value) for key, value in row.items()} for row in csv.DictReader(handle)]
    if {int(row["rate"]) for row in coefficients} != {44100, 48000, 96000, 192000} or len(coefficients) != 4:
        raise ValueError("Missing or duplicate rate")
    for row in coefficients:
        rate = int(row["rate"])
        wave = directory / f"poles-{rate}.wav"
        wave_rate, audio = wavfile.read(wave)
        if (wave_rate != rate or audio.shape != (4 * rate, 2)
                or audio.dtype != np.float32 or not np.isfinite(audio).all()):
            raise ValueError(f"Invalid rendered audio: {wave}")
        hashes[wave.name] = digest(wave)
        for channel, method in enumerate(("rbj", "explicit")):
            measured_hz, measured_t60 = measure(audio[:, channel].astype(np.float64), rate)
            a1, a2 = row[method + "_a1"], row[method + "_a2"]
            poles = np.roots([1.0, a1, a2])
            pole = poles[poles.imag > 0].item()
            predicted_hz = float(np.angle(pole) * rate / (2 * np.pi))
            predicted_t60 = float(-3 / (rate * np.log10(abs(pole))))
            reference = matlab[rate, method]
            matlab_hz, matlab_t60 = float(reference["pole_hz"]), float(reference["pole_t60"])
            cents = float(1200 * np.log2(measured_hz / row["target_hz"]))
            t60_error = 100 * (measured_t60 / row["target_t60"] - 1)
            checks = {
                "matlab_agreement": abs(predicted_hz - matlab_hz) < 1e-6
                and abs(predicted_t60 - matlab_t60) < 1e-6,
                "target": abs(cents) <= 5 and abs(t60_error) <= 15,
                "wave_agreement": abs(measured_hz - predicted_hz) <= 0.05
                and abs(measured_t60 / predicted_t60 - 1) <= 0.01,
            }
            row_result = {
                "rate": rate, "method": method,
                "matlab_hz": matlab_hz, "matlab_t60": matlab_t60,
                "numpy_hz": predicted_hz, "numpy_t60": predicted_t60,
                "wave_hz": measured_hz, "wave_t60": measured_t60,
                "target_error_cents": cents, "target_t60_error_percent": t60_error,
            }
            if method == "explicit":
                b0 = row["explicit_b0"]
                stimulus = np.zeros(len(audio))
                stimulus[0] = row["impulse"]
                y = lfilter([b0, 0, -b0], [1, a1, a2], stimulus)
                relative_error = float(np.max(np.abs(audio[:, channel] - y)) / np.max(np.abs(y)))
                row_result["normalized_peak_difference_scipy_dfii"] = relative_error
                checks["scipy_wave_agreement"] = relative_error < 1e-5
            row_result["checks"] = checks
            results.append(row_result)
    passed = all(all(row["checks"].values()) for row in results)
    report = {"passed": passed, "target_hz": 220, "target_t60_s": 3,
              "matlab": (directory / "matlab-version.txt").read_text().strip(),
              "python": sys.version.split()[0], "scipy": scipy.__version__, "numpy": np.__version__,
              "hashes": hashes, "results": results}
    (directory / "measurements.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    for row in results:
        print(f"{row['rate']:6} {row['method']:8} {row['wave_hz']:.6f} Hz "
              f"{row['wave_t60']:.6f} s {row['target_error_cents']:+.4f} cents")
    return passed


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description="Measure isolated ModalSynth ring-down WAVs.")
    parser.add_argument("directory", type=Path)
    raise SystemExit(0 if run(parser.parse_args().directory) else 1)
