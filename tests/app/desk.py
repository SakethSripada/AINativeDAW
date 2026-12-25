"""What the tests of the real application share: a screen, a home folder and the program in it.

Needs Xvfb and xdotool, and skips the test without them.
"""

import json
import os
import pathlib
import shutil
import subprocess
import sys
import time

APPLICATION, BRIDGE = sys.argv[1:3]
SHOTS = pathlib.Path(sys.argv[3]) if len(sys.argv) > 3 else None
SKIPPED = 77            # what CMake takes for a skipped test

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

    def __init__(self, home, seconds=60, application=APPLICATION):
        self.application = application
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
                                         "ALSA_CONFIG_PATH": "/dev/null",      # the bar about missing sound moves the buttons
                                         "JACK_DEFAULT_SERVER": os.environ.get("DAW_TEST_JACK", "none")}
        self.settings = self.home / ".config/SpritzDAW"
        self.settings.mkdir(parents=True)
        (self.settings / "SpritzDAW.settings").write_text(
            f'<?xml version="1.0"?><PROPERTIES><VALUE name="autosaveSeconds" val="{seconds}"/></PROPERTIES>')
        self.program = None

    def start(self, *arguments):
        self.program = subprocess.Popen([self.application, *arguments], env=self.environment, stderr=subprocess.DEVNULL)
        wait_for("the window", lambda: self.xdotool("search", "--onlyvisible", "--name", "SpritzDAW", check=False))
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
        return list((self.settings / "Recovery").glob("*/*.spritz"))

    def shoot(self, name):
        if SHOTS:
            subprocess.run(["import", "-window", "root", str(SHOTS / name)], env=self.environment, check=True)

    def close(self):
        if self.program and self.program.poll() is None:
            self.kill()
        self.screen.kill()
        self.screen.wait()
