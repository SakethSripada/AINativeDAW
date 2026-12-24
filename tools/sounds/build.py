#!/usr/bin/env python3
"""Makes the sound packs that assets/sounds describes.

    build.py --tool build/tools/sounds/daw-sounds --out <folder of packs> [pack ...]
    build.py --lock <pack>      reads the pinned sources again and writes their checksums
    build.py --out <folder of packs> --archive sounds-1.zip      makes the one file that a release holds

Needs ffmpeg with Vorbis, NumPy, and a connection to GitHub. Downloads are deleted as soon as they
are used. The archive comes out the same, byte for byte, from the same packs. cmake/Sounds.cmake names it
and its checksum, and puts what is in it into the application."""

import argparse
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import zipfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import recipes
import sources

DEFINITIONS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "assets", "sounds")
LOUDNESS, PEAK, DRUM_PEAK, LOUDEST_KEY = -16.0, -3.5, -6.0, -1.0
RECIPES = {"multisample": recipes.multisample, "kit": recipes.kit}


def definition_of(name):
    with open(os.path.join(DEFINITIONS, name + ".json"), encoding="utf-8") as file:
        return json.load(file)


def add_licenses(files, definition, folder):
    credits = []
    os.makedirs(os.path.join(folder, "LICENSES"), exist_ok=True)

    for name, source in definition["sources"].items():
        local = files.get(name, source["licenseFile"])
        shutil.move(local, os.path.join(folder, "LICENSES", name + ".txt"))
        credits.append({"work": source["work"], "author": source["author"], "license": source["license"],
                        "source": f"https://github.com/{source['repository']}/tree/{source['commit']}", "licenseFile": f"LICENSES/{name}.txt"})
    return credits


def tidy(definition, sounds, folder):
    """Leaves out sounds that the definition doesn't want, with the samples only they play, gives others a clearer name, and marks the rough ones."""
    font = definition["soundFont"]
    kept, names, unwanted, broken, rough = [], font.get("names", {}), font.get("leaveOut", ""), font.get("broken", []), font.get("rough", [])

    for sound in sounds:
        path = os.path.join(folder, sound["file"])
        if re.fullmatch(unwanted, sound["name"]) or sound["name"] in broken:
            os.remove(path)
            continue
        if sound["name"] in names:
            sound["name"] = names[sound["name"]]
            sound["file"] = sound["name"] + ".sfz"
            os.rename(path, os.path.join(folder, sound["file"]))
        if sound["name"] in rough:
            sound["rough"] = True
        kept.append(sound)

    used = set()
    for sound in kept:
        with open(os.path.join(folder, sound["file"]), encoding="utf-8") as file:
            used.update(re.findall(r"sample=samples/(\S+)", file.read()))
    for name in set(os.listdir(os.path.join(folder, "samples"))) - used:
        os.remove(os.path.join(folder, "samples", name))
    return kept


def level(tool, packs, pack):
    """Measures each sound as people will hear it, and sets its volume so that all are equally loud."""
    listing = subprocess.run([tool, "check", packs, pack + "/", "--step", "4", "--data"], check=True, capture_output=True, text=True, encoding="utf-8").stdout
    with open(os.path.join(packs, pack, "pack.json"), encoding="utf-8") as file:
        sounds = {f"{pack}/{sound['name']}": sound for sound in json.load(file)["sounds"]}

    for line in listing.splitlines():
        name, loudness, peak, loudest = line.split("\t")
        sound = sounds[name]
        gain = DRUM_PEAK - float(peak) if sound["category"] == "drums" else min(LOUDNESS - float(loudness), PEAK - float(peak))
        gain = min(gain, LOUDEST_KEY - float(loudest))
        path = os.path.join(packs, pack, sound["file"])
        with open(path, encoding="utf-8") as file:
            text = re.sub(r" global_volume=\S+", "", file.read())
        with open(path, "w", encoding="utf-8") as file:
            file.write(text.replace("<global>", f"<global> global_volume={max(-60, min(40, gain)):.2f}", 1))


def build(pack, tool, out):
    definition = definition_of(pack)
    with tempfile.TemporaryDirectory(dir=out, prefix=".making-") as work:
        downloads, made = os.path.join(work, "downloads"), os.path.join(work, pack)
        os.makedirs(downloads)
        files = sources.Files(definition, os.path.join(DEFINITIONS, pack + ".lock"), downloads)

        if "soundFont" in definition:
            local = files.get(definition["soundFont"]["source"], definition["soundFont"]["file"])
            subprocess.run([tool, "convert", local, pack, definition["name"], work], check=True)
            with open(os.path.join(made, "pack.json"), encoding="utf-8") as file:
                sounds = tidy(definition, json.load(file)["sounds"], made)
        else:
            os.makedirs(made)
            sounds = []
            for sound in definition["sounds"]:
                text = RECIPES[sound["recipe"]](files, sound, made)
                with open(os.path.join(made, sound["name"] + ".sfz"), "w", encoding="utf-8") as file:
                    file.write(text)
                sounds.append({"name": sound["name"], "file": sound["name"] + ".sfz", "category": sound["category"], "words": sound["words"]})

        content = {"name": definition["name"], "version": definition["version"], "sounds": sounds, "credits": add_licenses(files, definition, made)}
        with open(os.path.join(made, "pack.json"), "w", encoding="utf-8") as file:
            json.dump(content, file, indent=2, ensure_ascii=False)

        shutil.rmtree(downloads)
        level(tool, work, pack)
        shutil.rmtree(os.path.join(out, pack), ignore_errors=True)
        shutil.move(made, os.path.join(out, pack))


def archive(packs, path):
    """The files in order, without the time they were made. Recordings are compressed already."""
    with zipfile.ZipFile(path, "w") as target:
        for folder, folders, names in os.walk(packs):
            folders.sort()
            for name in sorted(names):
                full = os.path.join(folder, name)
                entry = zipfile.ZipInfo(os.path.relpath(full, packs).replace(os.sep, "/"))
                entry.external_attr = 0o644 << 16
                entry.compress_type = zipfile.ZIP_STORED if name.endswith(".ogg") else zipfile.ZIP_DEFLATED
                with open(full, "rb") as file:
                    target.writestr(entry, file.read())
    with open(path, "rb") as file:
        return hashlib.file_digest(file, "sha256").hexdigest()


def main():
    known = sorted(name[:-5] for name in os.listdir(DEFINITIONS) if name.endswith(".json"))
    parser = argparse.ArgumentParser(description="Makes the sound packs that assets/sounds describes.")
    parser.add_argument("packs", nargs="*", help="which ones; all of them if none is given: " + ", ".join(known) + ", starter-drums")
    parser.add_argument("--tool", help="the daw-sounds program")
    parser.add_argument("--out", help="the folder of packs")
    parser.add_argument("--lock", action="store_true", help="write the checksums of the sources instead")
    parser.add_argument("--archive", metavar="FILE", help="put every pack in the folder into this file instead, and print its checksum")
    options = parser.parse_args()

    try:
        if options.archive:
            if not options.out:
                parser.error("--out is needed")
            print(archive(options.out, options.archive))
            return
        for pack in options.packs or [*known, "starter-drums"]:
            if options.lock:
                with open(os.path.join(DEFINITIONS, pack + ".lock"), "w", encoding="utf-8") as file:
                    file.writelines(sources.lock(definition_of(pack)))
                continue
            if not options.tool or not options.out:
                parser.error("--tool and --out are needed")
            os.makedirs(options.out, exist_ok=True)
            tool, out = os.path.abspath(options.tool), os.path.abspath(options.out)
            if pack == "starter-drums":
                subprocess.run([tool, "starters", out], check=True)
                level(tool, out, pack)
            else:
                build(pack, tool, out)
            print(f"made {pack}")
    except (sources.Problem, OSError, subprocess.CalledProcessError) as problem:
        sys.exit(f"build.py: {problem}")


if __name__ == "__main__":
    main()
