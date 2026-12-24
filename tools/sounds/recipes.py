"""From single recordings to an instrument."""

import concurrent.futures
import os
import re

import numpy as np

import recording

NOTES = {"C": 0, "C#": 1, "D": 2, "D#": 3, "E": 4, "F": 5, "F#": 6, "G": 7, "G#": 8, "A": 9, "A#": 10, "B": 11}


def _key_of(match, sound):
    groups = match.groupdict()
    if groups.get("key"):
        return int(groups["key"])
    if "keys" in sound:
        return sound["keys"][groups["note"]]
    name, octave = re.fullmatch(r"([A-G]#?)(-?\d)", groups["note"]).groups()
    return NOTES[name] + 12 * (int(octave) + 1)


def _each(work, items):
    with concurrent.futures.ThreadPoolExecutor(2) as pool:
        return list(pool.map(work, items))


def _ranges(keys, reach):
    """Each recording serves the keys nearest to it."""
    keys = sorted(keys)
    lowest = {key: keys[i - 1] + (key - keys[i - 1]) // 2 + 1 if i else key - reach[0] for i, key in enumerate(keys)}
    highest = {key: lowest[keys[i + 1]] - 1 if i + 1 < len(keys) else key + reach[1] for i, key in enumerate(keys)}
    return {key: (max(0, lowest[key]), min(127, highest[key])) for key in keys}


def _region(sample, **settings):
    return f"<region> sample={sample}\n" + " ".join(f"{name}={value:g}" if isinstance(value, float) else f"{name}={value}" for name, value in settings.items() if value is not None) + "\n"


def _strengths(layers, limits):
    """The velocities of each layer, from soft to loud. The limits are the lowest of all but the first."""
    limits = [1, *limits, 128]
    return {layer: (limits[i], limits[i + 1] - 1) for i, layer in enumerate(layers)}


def multisample(files, sound, folder):
    """One recording for a few keys, in layers from soft to loud."""
    layers = sound.get("layers", [""])
    strengths = _strengths(layers, sound.get("limits", []))
    short = sound["short"]

    def prepare(item, below, longest):
        path, match = item
        local = files.get(sound["source"], path)
        audio = recording.read(local)
        files.forget(local)
        first = recording.onset(audio)
        audio = recording.cut(audio, first, max(first + 2000, recording.end(audio, below, longest)))
        peak = np.abs(audio).max()
        key, layer = _key_of(match, sound), match.groupdict().get("layer") or ""
        name = f"samples/{short}/{key:03}{'-' + str(layers.index(layer) + 1) if layer else ''}.ogg"
        recording.write(audio * 0.9 / peak, os.path.join(folder, name))
        gain = 20 * np.log10(peak / 0.9)
        return {"key": key, "layer": layer, "name": name, "gain": gain, "level": recording.level(audio), "cents": recording.pitch_error(audio, key)}

    samples = _each(lambda item: prepare(item, 60, sound.get("longest", 20)), files.matching(sound["source"], sound["files"]))
    loudest = [s for s in samples if s["layer"] == layers[-1]]
    balance = recording.smooth([s["key"] for s in loudest], [s["level"] for s in loudest], sound.get("balanceDegree", 2))
    keys = sorted({s["key"] for s in samples})
    # Some recordings lose more towards the high keys than the instrument does; this much of that is given back.
    evenness, middle = sound.get("evenness", 0), balance(np.mean(keys))
    cents = {key: [s["cents"] for s in samples if s["key"] == key and s["cents"] is not None and abs(s["cents"]) < 55] for key in keys}
    cents = {key: float(np.median(list)) for key, list in cents.items() if list}
    curve = recording.smooth(list(cents), list(cents.values())) if sound.get("isStretched") else np.poly1d([0.0])
    text = f"// {sound['name']}\n<global> {sound.get('settings', '')}\n"
    corrections = {}

    for key, (lowest, highest) in _ranges(keys, sound.get("reach", [3, 4])).items():
        inside = [s for s in samples if s["key"] == key]
        inside.sort(key=lambda s: layers.index(s["layer"]))
        # A grand piano is tuned a little wider than equal steps, which is kept, within limits.
        wanted = float(np.clip(curve(key), -6, 6))

        for i, s in enumerate(inside):
            # Where a layer wasn't recorded, the next softer one is played instead.
            low = 1 if i == 0 else strengths[s["layer"]][0]
            high = 127 if i + 1 == len(inside) else strengths[inside[i + 1]["layer"]][0] - 1
            corrections[key] = balance(key) + evenness * (middle - balance(key)) - s["level"]
            # A low string is as much out of tune when it is played softly, where that is harder to measure.
            error = cents.get(key) if sound.get("isStretched") and key < 48 or s["cents"] is None or abs(s["cents"]) >= 55 else s["cents"]
            tune = 0 if error is None else round(wanted - error)
            text += _region(s["name"], lokey=lowest, hikey=highest, lovel=low, hivel=high, pitch_keycenter=key, tune=tune or None,
                            volume=round(float(s["gain"] + corrections[key]), 2))

    if "release" in sound:
        text = f"<control> label_cc20={sound['release']['name']} set_cc20={sound['release']['start']}\n" + text
        text += _releases(files, sound, folder, corrections)
    return text


def _releases(files, sound, folder, corrections):
    """What a key and its damper sound like when it is let go. It is quieter the longer the note has rung."""
    release = sound["release"]
    layers = release["layers"]
    strengths = _strengths(layers, release["limits"])

    def prepare(item):
        path, match = item
        local = files.get(sound["source"], path)
        audio = recording.read(local)
        files.forget(local)
        audio = recording.cut(audio, 0, recording.end(audio, 50, 2))
        peak = np.abs(audio).max()
        key, layer = _key_of(match, sound), match.group("layer")
        name = f"samples/{sound['short']}/release-{key:03}-{layers.index(layer) + 1}.ogg"
        recording.write(audio * 0.9 / peak, os.path.join(folder, name))
        return layer, key, name, 20 * np.log10(peak / 0.9)

    samples = _each(prepare, files.matching(sound["source"], release["files"]))
    text = "<group> trigger=release loop_mode=one_shot amplitude_oncc20=100 rt_decay=4 amp_veltrack=0\n"

    for layer in layers:
        inside = {key: (name, gain) for owner, key, name, gain in samples if owner == layer}
        low, high = strengths[layer]
        for key, (lowest, highest) in _ranges(inside, sound["release"].get("reach", [3, 4])).items():
            name, gain = inside[key]
            nearest = min(corrections, key=lambda other: abs(other - key))
            text += _region(name, lokey=lowest, hikey=highest, lovel=low, hivel=high, pitch_keycenter=key,
                            volume=round(float(gain + min(0, corrections[nearest]) + release["volume"]), 2))
    return text


def kit(files, sound, folder):
    """Drums heard through close and room microphones, each with its own level."""
    text = f"// {sound['name']}\n<control>"
    for number, microphone in enumerate(sound["microphones"]):
        text += f" label_cc{20 + number}={microphone['name']} set_cc{20 + number}={microphone['start']}"
    text += "\n<global> loop_mode=one_shot pitch_keytrack=0 ampeg_release=0.3 " + sound.get("settings", "") + "\n"

    for piece in sound["pieces"]:
        text += _piece(files, sound, piece, folder)
    return text


def _piece(files, sound, piece, folder):
    hits = {}
    for microphone, pattern in piece["microphones"].items():
        for path, match in files.matching(sound["source"], pattern):
            layer, turn = int(match["layer"]), int(match.groupdict().get("turn") or 1)
            if layer in piece.get("layers", [layer]) and turn <= piece.get("turns", 99):
                hits.setdefault((layer, turn), {})[microphone] = path

    if piece.get("pairs"):
        # Where every strength was played once, neighbours take turns.
        size, ordered = piece["pairs"], [hits[hit] for hit in sorted(hits)]
        hits = {(i // size, i % size + 1): hit for i, hit in enumerate(ordered)}

    def prepare(item):
        (layer, turn), paths = item
        tracks = {}
        for microphone, path in paths.items():
            local = files.get(sound["source"], path)
            tracks[microphone] = recording.read(local)
            files.forget(local)

        length = max(len(track) for track in tracks.values())
        result = {}
        for number, microphone in enumerate(sound["microphones"]):
            mixed = np.zeros((length, 2))
            for name, gain in microphone["mix"].items():
                if name in tracks:
                    mixed[: len(tracks[name])] += tracks[name] * 10 ** (gain / 20)
            result[number] = mixed

        # All microphones are cut at the same place, so that the room stays as far away as it was.
        first = recording.onset(result[0])
        whole = result[0] + result[1] * 0.5
        last = max(first + 2000, recording.end(whole, 55, piece.get("longest", 4)))
        written = []
        for number, audio in result.items():
            audio = recording.cut(audio, first, last)
            peak = max(np.abs(audio).max(), 1e-6)
            name = f"samples/{sound['short']}/{piece['name']}-{layer + 1}-{turn}-{number + 1}.ogg"
            recording.write(audio * 0.9 / peak, os.path.join(folder, name))
            written.append((name, 20 * np.log10(peak / 0.9)))
        return layer, turn, recording.level(recording.cut(whole, first, last)), written

    done = _each(prepare, sorted(hits.items()))
    layers = sorted({layer for layer, *_ in done})
    loudest = max(level for layer, _, level, _ in done if layer == layers[-1])
    limits = [round(128 * ((i + 1) / len(layers)) ** 0.8) for i in range(len(layers) - 1)]
    strengths = _strengths(layers, limits)
    choke = f" group={piece['choke']} off_by={piece['choke']} off_mode=time off_time=0.04" if "choke" in piece else ""
    text = f"<group> amp_veltrack={piece.get('dynamics', 80)}{choke}\n"

    for layer, turn, level, written in done:
        turns = sum(1 for other, *_ in done if other == layer)
        for key, tune in piece["keys"].items():
            for number, (name, gain) in enumerate(written):
                text += _region(name, key=key, lovel=strengths[layer][0], hivel=strengths[layer][1], seq_length=turns, seq_position=turn, tune=tune or None,
                                **{f"amplitude_oncc{20 + number}": 100}, volume=round(float(gain + loudest - level + piece.get("volume", 0)), 2))
    return text
