"""Measuring recordings and preparing them for a pack."""

import os
import subprocess

import numpy as np

RATE = 44100


def read(path):
    """Two channels, or one if the file has one."""
    channels = int(subprocess.run(["ffprobe", "-v", "error", "-select_streams", "a:0", "-show_entries", "stream=channels", "-of", "csv=p=0", path],
                                  check=True, capture_output=True).stdout.split(b",")[0])
    raw = subprocess.run(["ffmpeg", "-v", "error", "-i", path, "-map", "a:0", "-ar", str(RATE), "-f", "f32le", "-"], check=True, capture_output=True).stdout
    audio = np.frombuffer(raw, "<f4").reshape(-1, channels).astype(np.float64)
    return audio - audio.mean(axis=0)


def write(audio, path):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    subprocess.run(["ffmpeg", "-v", "error", "-y", "-f", "f32le", "-ar", str(RATE), "-ac", str(audio.shape[1]), "-i", "-", "-map_metadata", "-1", "-fflags", "+bitexact",
                    "-flags:a", "+bitexact", "-c:a", "libvorbis", "-q:a", "6", path], input=audio.astype("<f4").tobytes(), check=True)


def onset(audio):
    """Where the sound begins: shortly before it first comes within 26 dB of its early peak. A noise of
    the finger that comes long before the note is left out."""
    loud = np.abs(audio).max(axis=1)
    early = loud[: int(1.5 * RATE)].max()
    first, clear = (int(np.argmax(loud > early * part)) for part in (0.05, 0.1))
    return max(0, first - int(0.002 * RATE), clear - int(0.015 * RATE))


def end(audio, below, longest):
    """Where it has fallen this many dB below its peak for good."""
    size = int(0.05 * RATE)
    blocks = np.sqrt((audio[: len(audio) // size * size] ** 2).mean(axis=1).reshape(-1, size).mean(axis=1))
    heard = np.nonzero(blocks > blocks.max() * 10 ** (-below / 20))[0]
    return min(len(audio), int((heard[-1] + 2) * size) if len(heard) else len(audio), int(longest * RATE))


def cut(audio, first, last):
    part = audio[first:last].copy()
    fade_in, fade_out = min(len(part), int(0.0005 * RATE)), min(len(part), int(0.15 * RATE), len(part) // 3)
    part[:fade_in] *= np.linspace(0, 1, fade_in)[:, None]
    part[len(part) - fade_out :] *= (np.cos(np.linspace(0, np.pi, fade_out)) * 0.5 + 0.5)[:, None]
    return part


def level(audio):
    """The loudest 0.3 s of the first half second, in dB."""
    size = int(0.3 * RATE)
    parts = [audio[start : start + size] for start in range(0, int(0.25 * RATE), int(0.1 * RATE)) if start == 0 or len(audio) >= start + size]
    return 10 * np.log10(max((part**2).sum() / size / audio.shape[1] for part in parts) + 1e-12)


def pitch_error(audio, key):
    """Cents away from the key, or None if it can't be told. Plucked strings begin sharp, so this is the
    middle between the first second and a longer time."""
    errors = [error for seconds in (1.25, 2.15) if (error := _pitch_error(audio, key, seconds)) is not None]
    return float(np.mean(errors)) if errors else None


def _pitch_error(audio, key, seconds):
    """Partials of strings are sharper the higher
    they are, so the lowest strong ones are fitted together with that stretch."""
    part = audio.sum(axis=1)[int(0.15 * RATE) : int(seconds * RATE)]
    if len(part) < RATE // 3:
        return None
    size = 1 << 19
    spectrum = np.abs(np.fft.rfft(part * np.hanning(len(part)), size))
    hz = 440 * 2 ** ((key - 69) / 12)
    numbers, found, weights = [], [], []

    for n in range(1, 9):
        low, high = (int(hz * n * 2 ** (side * 60 / 1200) * size / RATE) for side in (-1, 1))
        if high >= len(spectrum) - 1:
            break
        top = low + int(np.argmax(spectrum[low : high + 1]))
        if top in (low, high) or spectrum[top] < spectrum.max() * 0.02:
            continue
        a, b, c = np.log(spectrum[top - 1 : top + 2] + 1e-20)
        exact = top + 0.5 * (a - c) / (a - 2 * b + c)
        numbers.append(n)
        found.append(1200 * np.log2(exact * RATE / size / (hz * n)))
        weights.append(np.sqrt(spectrum[top]))

    if not numbers:
        return None
    if len(numbers) < 3:
        return float(np.average(found, weights=weights))
    stretch = np.vstack([np.ones(len(numbers)), np.square(numbers)]).T
    w = np.array(weights)[:, None]
    solution = np.linalg.lstsq(stretch * w, np.array(found) * w[:, 0], rcond=None)[0]
    return float(solution[0] + solution[1])


def smooth(keys, values, degree=3):
    """A smooth curve through measured values, which one odd recording doesn't bend."""
    keys, values = np.array(keys, float), np.array(values, float)
    weights = np.ones(len(keys))
    curve = np.poly1d([values.mean()])

    for _ in range(8):
        curve = np.poly1d(np.polyfit(keys, values, min(degree, len(set(keys)) - 1), w=weights))
        weights = 1 / np.maximum(1, np.abs(values - curve(keys)))
    return curve
