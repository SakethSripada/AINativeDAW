"""Moves the application with its sounds to another place, as after a download, and plays the piano there.

    packed_test.py <SpritzDAW> <daw-mcp> [folder for screenshots]

The home folder is empty and DAW_SOUNDS isn't set. Skipped if the application was built without recorded sounds.
"""

import os
import pathlib
import re
import shutil
import sys
import tempfile

from desk import APPLICATION, SKIPPED, Desk

if not (pathlib.Path(APPLICATION).parent / "Sounds" / "core-piano").is_dir():
    print("skipped: the application was built without recorded sounds")
    sys.exit(SKIPPED)

os.environ.pop("DAW_SOUNDS", None)

with tempfile.TemporaryDirectory() as folder:
    place, home = pathlib.Path(folder) / "Applications", pathlib.Path(folder) / "home"
    shutil.copytree(pathlib.Path(APPLICATION).parent / "Sounds", place / "Sounds")
    shutil.copy2(APPLICATION, place)
    home.mkdir(mode=0o700)       # a socket is only opened where nobody else can reach it
    desk = Desk(str(home), application=str(place / pathlib.Path(APPLICATION).name))

    try:
        desk.start()
        desk.ask("edit", label="Piano", script="t = track.add('Piano'); d = device.add(t, 'instrument', preset='Concert Piano'); "
                                               "clip.add(t, at=1, len=2bar, notes='C4@1:4 E4@1:4 G4@1:4 | A3@1:4 C4@1:4 E4@1:4'); song.tempo = 100")
        heard = desk.ask("listen", bars="1..2")
        desk.shoot("piano.png")
        print(heard)
        loudness = float(re.search(r"level: (-?[0-9.]+)", heard).group(1))
        assert -40 < loudness < -5, "the piano can't be heard"

        # What the person adds goes into the settings folder and never beside the program.
        listing = desk.ask("edit", label="List", script="sound.list('piano')")
        assert "core-piano/Concert Grand" in listing, listing
        assert not (desk.settings / "Sounds").exists()
        print("ok")
    finally:
        desk.close()
