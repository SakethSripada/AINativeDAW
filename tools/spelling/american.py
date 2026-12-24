#!/usr/bin/env python3
"""Gives everything in this repository its American spelling: texts, comments, names in code, and files.

    python3 tools/spelling/american.py            changes what is still British
    python3 tools/spelling/american.py --check    changes nothing and fails if something is

It goes by the lists in american.txt beside it. Running it twice changes nothing more, so it can also be
run on a branch that comes late. Names that JUCE or the engine chose stay, and so do the ids that
projects are saved with and other old names, which stand in storedAs ("...") and formerly ("...")."""

import fnmatch
import re
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]

NAME = re.compile(r"\\.|[A-Za-z_][A-Za-z0-9_]*")              # or what a backslash escapes, as in "\nHumanize"
PART = re.compile(r"[A-Z]+(?![a-z])|[A-Z]?[a-z]+")          # "trackColour" is track and Colour
COLUMN = re.compile(r"( {2,})")

# What a word that the list has forgotten would look like.
SUSPECT = re.compile(r"[a-z]{2,}our(s|ed|ing|ful|able|ite|ites|al)?|[a-z]{3,}is(e|ed|es|er|ers|ing|ation|ations|able)|[a-z]+lys(e|ed|er|ers|ing)"
                     r"|[a-z]{2,}(b|c|d|g|p|t|v)re|[a-z]+ogue|[a-z]{2,}wards")


class Lists:
    def __init__(self, path):
        sections = {}
        for line in path.read_text(encoding="utf-8").splitlines():
            if line.startswith("["):
                section = sections.setdefault(line.strip("[]"), [])
            elif line.strip() and not line.startswith("#"):
                section.append(line)

        self.words = dict(line.split() for line in sections["words"])
        self.their_names = re.compile("|".join(f"(?:{p})" for p in sections["theirs"]))
        self.their_texts = re.compile("|".join(f"(?:{p})" for p in sections["theirs in text"]))
        self.ours = {tuple(line.split()) for line in sections["ours"]}
        self.skipped = sections["skip"]
        self.american = {word for line in sections["american"] for word in line.split()} | set(self.words.values())

    def is_skipped(self, name):
        return any(fnmatch.fnmatch(name, pattern) for pattern in self.skipped)


def in_the_case_of(old, new):
    if old.isupper():
        return new.upper()
    return new.capitalize() if old[0].isupper() else new


def translate(lists, text, name, on_part):
    """The text with on_part applied to each part of each name that is ours."""
    def on_name(match):
        word = match.group()
        if word[0] == "\\" or (lists.their_names.fullmatch(word) and (name, word) not in lists.ours):
            return word
        return PART.sub(lambda part: on_part(part.group()), word)

    result, done = [], 0
    for theirs in lists.their_texts.finditer(text):
        result += [NAME.sub(on_name, text[done:theirs.start()]), theirs.group()]
        done = theirs.end()
    return "".join(result) + NAME.sub(on_name, text[done:])


def americanized(lists, text, name=""):
    def on_part(part):
        new = lists.words.get(part.lower())
        return part if new is None else in_the_case_of(part, new)

    new_text = translate(lists, text, name, on_part)
    return "\n".join(map(in_the_same_columns, text.split("\n"), new_text.split("\n")))


def in_the_same_columns(old, new):
    """American words are shorter. What stands in a column, such as a comment, is kept there."""
    if old == new:
        return old

    result, column = "", 0
    for was, now in zip(COLUMN.split(old), COLUMN.split(new)):
        column += len(was)
        is_gap = was == now and was.isspace() and result.strip() and result.count('"') % 2 == 0
        result += now + " " * (column - len(result) - len(now) if is_gap else 0)
    return result


def suspects(lists, text, name=""):
    found = set()

    def on_part(part):
        word = part.lower()
        singular = re.sub(r"(d|r|rs|s)$", "", word)
        if SUSPECT.fullmatch(word) and not {word, singular, re.sub(r"ing$", "e", word), re.sub(r"ed$", "", word)} & lists.american:
            found.add(part)
        return part

    translate(lists, text, name, on_part)
    return found


def files():
    listed = subprocess.run(["git", "ls-files", "-z", "--cached", "--others", "--exclude-standard"], cwd=ROOT, check=True, capture_output=True).stdout
    return sorted(name for name in set(listed.decode().split("\0")) if name and (ROOT / name).is_file())


def main():
    checks = sys.argv[1:] == ["--check"]
    if sys.argv[1:] and not checks:
        sys.exit(__doc__)

    lists = Lists(HERE / "american.txt")
    problems, changed = [], 0

    for name in files():
        if lists.is_skipped(name):
            continue

        path = ROOT / name
        data = path.read_bytes()
        if b"\0" in data:
            continue

        text = data.decode("utf-8")
        new_text, new_name = americanized(lists, text, name), americanized(lists, name)

        if checks:
            if new_name != name:
                problems.append(f"{name}: the file should be called {new_name}")
            for number, (old, new) in enumerate(zip(text.split("\n"), new_text.split("\n")), 1):
                if old != new:
                    problems.append(f"{name}:{number}: {old.strip()}")
                elif found := suspects(lists, old, name):
                    problems.append(f"{name}:{number}: {', '.join(sorted(found))}? Add it to american.txt, under [words] or [american]")
            continue

        if new_text != text:
            path.write_bytes(new_text.encode("utf-8"))
        if new_name != name:
            target = ROOT / new_name
            if target.exists() and not target.samefile(path):
                sys.exit(f"{name} should be called {new_name}, but there is such a file already")
            target.parent.mkdir(parents=True, exist_ok=True)
            path.rename(target)
            if not any(path.parent.iterdir()):
                path.parent.rmdir()
        changed += new_text != text or new_name != name

    if checks:
        print("\n".join(problems) or "everything is in American English")
        sys.exit(1 if problems else 0)
    print(f"{changed} files changed")


if __name__ == "__main__":
    main()
