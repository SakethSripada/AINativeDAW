"""Kills the real application in the middle of work and checks that the work comes back.

    crash_test.py <AINativeDAW> <daw-mcp> [folder for screenshots]

Needs Xvfb and xdotool, and is skipped without them.
"""

import json
import os
import pathlib
import shutil
import subprocess
import sys
import tempfile
import time

APPLICATION, BRIDGE = sys.argv[1:3]
SHOTS = pathlib.Path(sys.argv[3]) if len(sys.argv) > 3 else None
SKIPPED = 77

if not sys.platform.startswith("linux") or not all(map(shutil.which, ["Xvfb", "xdotool"])):
    print("skipped: needs Xvfb and xdotool")
    sys.exit(SKIPPED)


def wait_for(what, condition, seconds=20):
    deadline = time.time() + seconds
    while time.time() < deadline:
        if result := condition():
            return result
        time.sleep(0.1)
    raise AssertionError(f"timed out waiting for {what}")


class Desk:
    """A screen, a home folder and the application."""

    def __init__(self, home, seconds):
        read, write = os.pipe()
        self.screen = subprocess.Popen(["Xvfb", "-displayfd", str(write), "-screen", "0", "1600x1000x24"],
                                       pass_fds=[write], stderr=subprocess.DEVNULL)
        os.close(write)
        with os.fdopen(read) as pipe:
            display = ":" + pipe.readline().strip()
        self.home = pathlib.Path(home)
        self.socket = str(self.home / "socket")
        self.environment = os.environ | {"DISPLAY": display, "HOME": home, "XDG_CONFIG_HOME": str(self.home / ".config"),
                                         "DAW_MCP_SOCKET": self.socket,
                                         "ALSA_CONFIG_PATH": "/dev/null"}      # the bar about missing sound moves the buttons
        self.settings = self.home / ".config/AINativeDAW"
        self.settings.mkdir(parents=True)
        (self.settings / "AINativeDAW.settings").write_text(
            f'<?xml version="1.0"?><PROPERTIES><VALUE name="autosaveSeconds" val="{seconds}"/></PROPERTIES>')
        self.program = None

    def start(self, *arguments):
        self.program = subprocess.Popen([APPLICATION, *arguments], env=self.environment, stderr=subprocess.DEVNULL)
        wait_for("the window", lambda: self.xdotool("search", "--onlyvisible", "--name", "AINativeDAW", check=False))
        wait_for("the socket", lambda: self.ask("read", q="song", quiet=True))
        time.sleep(1)       # until it has painted

    def kill(self):
        self.program.kill()
        self.program.wait()

    def xdotool(self, *arguments, check=True):
        return subprocess.run(["xdotool", *arguments], env=self.environment, check=check, capture_output=True, text=True).stdout.strip()

    def click(self, x, y):
        self.xdotool("mousemove", str(x), str(y), "sleep", "0.1", "click", "1")
        time.sleep(0.5)

    def ask(self, tool, quiet=False, **arguments):
        messages = [{"jsonrpc": "2.0", "id": 1, "method": "initialize",
                     "params": {"protocolVersion": "2025-11-25", "capabilities": {}, "clientInfo": {"name": "tester", "version": "1"}}},
                    {"jsonrpc": "2.0", "method": "notifications/initialized"},
                    {"jsonrpc": "2.0", "id": 2, "method": "tools/call", "params": {"name": tool, "arguments": arguments}}]
        with subprocess.Popen([BRIDGE], env=self.environment, stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True) as bridge:
            for message in messages:
                bridge.stdin.write(json.dumps(message) + "\n")
            bridge.stdin.flush()
            bridge.stdout.readline()
            result = json.loads(bridge.stdout.readline())["result"]
        text = result["content"][0]["text"]
        if result.get("isError"):
            if quiet:
                return None
            raise AssertionError(text)
        return text

    def copies(self):
        return list((self.settings / "Recovery").glob("*/*.song"))

    def shoot(self, name):
        if SHOTS:
            subprocess.run(["import", "-window", "root", str(SHOTS / name)], env=self.environment, check=True)

    def close(self):
        if self.program and self.program.poll() is None:
            self.kill()
        self.screen.kill()
        self.screen.wait()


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
    target = desk.home / "Night bus 1.2.song"
    desk.xdotool("key", "ctrl+a")
    desk.xdotool("type", "--delay", "30", str(target)[:-5])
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
    backups = wait_for("a backup", lambda: list((desk.home / "Backups").glob("Night bus 1.2 *.song")))
    assert 'bpm="97' in backups[0].read_text()
    wait_for("the new version", lambda: 'bpm="150' in target.read_text())


with tempfile.TemporaryDirectory() as home:
    desk = Desk(home, seconds=1)
    desk.recover_button = (1421, 129)
    try:
        test_recovery(desk)
        test_save(desk)
        print("ok")
    finally:
        desk.close()
