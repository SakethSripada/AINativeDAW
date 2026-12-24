"""Downloading recordings. Every file is pinned to a commit and has its SHA-256 in the lock file."""

import hashlib
import os
import re
import subprocess
import tempfile
import urllib.parse
import urllib.request


class Problem(Exception):
    pass


def _url(source, path):
    return f"https://raw.githubusercontent.com/{source['repository']}/{source['commit']}/{urllib.parse.quote(path)}"


def _fetch(url):
    with urllib.request.urlopen(url, timeout=120) as answer:
        return answer.read()


def patterns(definition):
    """(source, pattern) for everything a pack is made of, with the licenses."""
    wanted = [(name, re.escape(source["licenseFile"])) for name, source in definition["sources"].items()]

    for sound in definition.get("sounds", []):
        parts = [sound, *sound.get("pieces", []), *([sound["release"]] if "release" in sound else [])]
        for part in parts:
            source = part.get("source", sound["source"])
            wanted += [(source, pattern) for pattern in ([part["files"]] if "files" in part else [])]
            if isinstance(part.get("microphones"), dict):
                wanted += [(source, pattern) for pattern in part["microphones"].values()]

    if "soundFont" in definition:
        wanted.append((definition["soundFont"]["source"], re.escape(definition["soundFont"]["file"])))
    return wanted


def lock(definition):
    """Reads every matching file of the pinned commits once and returns the lines of a lock file."""
    lines = []

    for name, source in definition["sources"].items():
        with tempfile.TemporaryDirectory() as folder:
            url = f"https://github.com/{source['repository']}"
            git = ["git", "-C", folder]
            subprocess.run([*git, "init", "-q", "--bare"], check=True)
            subprocess.run([*git, "fetch", "-q", "--depth=1", "--filter=blob:none", url, source["commit"]], check=True)
            listing = subprocess.run([*git, "ls-tree", "-r", "-z", "--name-only", "FETCH_HEAD"], check=True, capture_output=True).stdout.decode()

        matching = set()
        for pattern in (pattern for owner, pattern in patterns(definition) if owner == name):
            found = {path for path in listing.split("\0") if re.fullmatch(pattern, path)}
            if not found:
                raise Problem(f"nothing in {name} matches {pattern}")
            matching |= found

        for path in sorted(matching):
            content = _fetch(_url(source, path))
            lines.append(f"{hashlib.sha256(content).hexdigest()} {len(content)} {name} {path}\n")

    return lines


class Files:
    """The files of a pack. Each is downloaded when it is needed and deleted again with forget()."""

    def __init__(self, definition, lock_path, folder):
        self.sources = definition["sources"]
        self.folder = folder
        self.locked = {}

        with open(lock_path, encoding="utf-8") as lines:
            for line in lines:
                digest, size, source, path = line.rstrip("\n").split(" ", 3)
                self.locked[(source, path)] = (digest, int(size))

    def matching(self, source, pattern):
        """(path, match) for each file whose whole path fits."""
        found = [(path, re.fullmatch(pattern, path)) for owner, path in self.locked if owner == source]
        return [(path, match) for path, match in found if match]

    def get(self, source, path):
        digest, size = self.locked[(source, path)]
        content = _fetch(_url(self.sources[source], path))
        if len(content) != size or hashlib.sha256(content).hexdigest() != digest:
            raise Problem(f"{path} is not the file that was checked")

        # The name is made up here, so that a path from outside can't lead anywhere else.
        local = os.path.join(self.folder, digest + os.path.splitext(path)[1].lower())
        with open(local, "wb") as file:
            file.write(content)
        return local

    @staticmethod
    def forget(local):
        os.remove(local)
