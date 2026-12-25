"""Uses plugins in the real application: finds them beside broken ones, and lives through one that crashes.

    plugins_test.py <SpritzDAW> <daw-mcp> <Test Set.clap> [folder for screenshots]
"""

import os
import re
import shutil
import sys
import tempfile
import time

PLUGINS = sys.argv.pop(3)

from desk import Desk, wait_for


def test_search(desk):
    folder = desk.home / ".clap"
    folder.mkdir()
    copy = shutil.copytree if os.path.isdir(PLUGINS) else shutil.copy
    copy(PLUGINS, folder / "good.clap")
    copy(PLUGINS, folder / "crash.clap")
    (folder / "noise.clap").write_text("no program")

    # It searches by itself when it starts.
    desk.start()
    wait_for("the search", lambda: "not running" in desk.ask("read", q="plugins.scan"), seconds=60)
    assert '"Test Tone"' in desk.ask("read", q="plugins('test company')")
    blocked = desk.ask("read", q="plugins.blocked")
    assert '"crash", CLAP: crashed while it was examined' in blocked, blocked
    assert '"noise", CLAP: could not be loaded' in blocked, blocked


def tone(desk):
    """The number that the plugin has in the song."""
    track = re.search(r't\d+(?= "?Keys)', desk.ask("read", q="tracks")).group(0)
    return re.search(r"\bd\d+", desk.ask("read", q=track)).group(0)


def test_crash(desk):
    """The plugin takes the program down while a song is opened. The next start opens the song without it."""
    desk.ask("edit", label="Tone", script="k = track.add('Keys'); d = device.add(k, 'Test Tone'); d.Level = 150%; clip.add(k, at=1, len=1bar, notes='C4@1:4')")
    wait_for("an autosave", desk.copies)
    time.sleep(1.5)
    desk.kill()

    desk.environment["TEST_CLAP_CRASHES"] = "1"
    desk.start()
    desk.click(*desk.recover_button)
    wait_for("the crash", lambda: desk.program.poll() is not None)
    assert desk.copies(), "the song is still there"

    desk.start()
    desk.click(*desk.recover_button)
    wait_for("the recovered song", lambda: "Keys" in desk.ask("read", q="tracks"))
    text = desk.ask("read", q=tone(desk))
    desk.shoot("plugin-blocked.png")
    assert "crashed this program" in text, text

    # Once it is mended it comes back where it was, with its settings.
    wait_for("an autosave", desk.copies)
    desk.kill()
    del desk.environment["TEST_CLAP_CRASHES"]
    desk.start()
    desk.click(*desk.recover_button)
    wait_for("the recovered song", lambda: "Keys" in desk.ask("read", q="tracks"))
    desk.ask("edit", label="Again", script="plugin.retry('Test Tone')")
    level = tone(desk) + ".Level"
    wait_for("the plugin", lambda: "150 %" in (desk.ask("read", q=level, quiet=True) or ""))
    desk.shoot("plugin-back.png")


def test_crash_later(desk):
    """The plugin takes the program down while it makes sound. The next start says which one it was, and asks."""
    wait_for("an autosave", desk.copies)
    desk.kill()
    desk.environment["TEST_CLAP_CRASHES"] = "playing"
    desk.start()
    desk.click(*desk.recover_button)
    wait_for("the recovered song", lambda: "Keys" in desk.ask("read", q="tracks"))
    track = re.search(r't\d+(?= "?Keys)', desk.ask("read", q="tracks")).group(0)
    try:
        desk.ask("edit", label="Freeze", script=f"{track}.frozen = on")
    except Exception:
        pass                            # it is gone before it answers
    wait_for("the crash", lambda: desk.program.poll() is not None)

    desk.start()
    time.sleep(1)
    desk.shoot("plugin-crashed.png")
    desk.click(*desk.stop_button)
    assert '"Test Tone"' in desk.ask("read", q="plugins.blocked"), desk.ask("read", q="plugins.blocked")
    desk.click(*desk.recover_button)
    wait_for("the recovered song", lambda: "Keys" in desk.ask("read", q="tracks"))
    assert "crashed this program" in desk.ask("read", q=tone(desk))


with tempfile.TemporaryDirectory() as home:
    os.environ["CLAP_PATH"] = ""
    desk = Desk(home, seconds=1)
    desk.recover_button = (1421, 137)
    desk.stop_button = (1535, 145)
    try:
        test_search(desk)
        test_crash(desk)
        test_crash_later(desk)
        print("ok")
    finally:
        desk.close()
