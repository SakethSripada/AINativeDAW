"""Kills the real application in the middle of work and checks that the work comes back.

    crash_test.py <SpritzDAW> <daw-mcp> [folder for screenshots]
"""

import tempfile
import time

from desk import Desk, wait_for


def test_recovery(desk):
    desk.start()
    time.sleep(2)
    assert not desk.copies(), "a project without changes needs no copy"

    desk.ask("edit", label="Bass", script="b = track.add('Deep bass'); clip.add(b, at=1, len=2bar, notes='A1@1:2 | C2@1:4'); song.tempo = 97")
    wait_for("an autosave", desk.copies)
    time.sleep(0.5)
    before = desk.ask("read", q="song;tracks;clips()").split("\n", 1)[1]
    desk.kill()
    assert len(desk.copies()) == 1

    desk.start()
    desk.shoot("recovery-offer.png")
    assert "Deep bass" not in desk.ask("read", q="tracks"), "nothing is opened without asking"
    desk.click(*desk.recover_button)
    wait_for("the recovered project", lambda: "Deep bass" in desk.ask("read", q="tracks"))
    desk.shoot("recovered.png")
    assert desk.ask("read", q="song;tracks;clips()").split("\n", 1)[1] == before

    # The copy has to outlast a second crash before anything was saved.
    desk.kill()
    assert len(desk.copies()) == 1
    desk.start()
    desk.click(*desk.recover_button)
    wait_for("the recovered project", lambda: "Deep bass" in desk.ask("read", q="tracks"))


def test_save(desk):
    """Saving through the dialog: the name can be typed at once, and the copy is no longer needed."""
    desk.xdotool("key", "ctrl+s")
    time.sleep(1.5)
    desk.shoot("save-dialog.png")
    target = desk.home / "Night bus 1.2.spritz"
    desk.xdotool("key", "ctrl+a")
    desk.xdotool("type", "--delay", "30", str(target.with_suffix("")))
    desk.shoot("save-dialog-typed.png")
    desk.xdotool("key", "Return")
    time.sleep(0.5)
    desk.xdotool("key", "Return")       # the first one only follows the path that was typed
    wait_for("the saved file", target.exists)
    wait_for("the copy to go", lambda: not desk.copies())

    # A second save keeps the version before.
    desk.ask("edit", label="Faster", script="song.tempo = 150")
    desk.click(900, 560)                # without a window manager nothing has the focus once a dialog closes
    desk.xdotool("key", "ctrl+s")
    backups = wait_for("a backup", lambda: list((desk.home / "Backups").glob("Night bus 1.2 *.spritz")))
    assert 'bpm="97' in backups[0].read_text()
    wait_for("the new version", lambda: 'bpm="150' in target.read_text())


with tempfile.TemporaryDirectory() as home:
    desk = Desk(home, seconds=1)
    desk.recover_button = (1421, 137)
    try:
        test_recovery(desk)
        test_save(desk)
        print("ok")
    finally:
        desk.close()
