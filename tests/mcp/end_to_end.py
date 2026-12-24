"""Drives the real daw-mcp and daw-headless as an MCP client does.

    end_to_end.py <daw-headless> <daw-mcp> [--measure]

With --measure it also prints the size of the tool definitions and how long calls take.
"""

import atexit
import json
import os
import statistics
import subprocess
import sys
import tempfile
import threading
import time
import uuid

HEADLESS, BRIDGE = sys.argv[1:3]
MEASURE = "--measure" in sys.argv


class Host:
    def __init__(self, address, *options):
        self.process = subprocess.Popen([HEADLESS, "--socket", address, *options],
                                        stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
        atexit.register(self.process.kill)      # when a test fails
        for line in self.process.stdout:
            if line.startswith("listening"):
                break
        else:
            raise RuntimeError("daw-headless didn't start")
        threading.Thread(target=self.process.stdout.read, daemon=True).start()

    def stop(self):
        self.process.terminate()
        self.process.wait(10)


class Client:
    def __init__(self, address, name="tester", version="2025-11-25"):
        self.process = subprocess.Popen([BRIDGE, "--socket", address], stdin=subprocess.PIPE, stdout=subprocess.PIPE)
        self.last_id = 0
        self.hello = self.request("initialize", protocolVersion=version, capabilities={},
                                  clientInfo={"name": name, "version": "1"})["result"]
        self.write({"jsonrpc": "2.0", "method": "notifications/initialized"})

    def write(self, message):
        self.process.stdin.write(json.dumps(message).encode() + b"\n")
        self.process.stdin.flush()

    def request(self, method, **params):
        self.last_id += 1
        self.write({"jsonrpc": "2.0", "id": self.last_id, "method": method, "params": params})
        reply = json.loads(self.process.stdout.readline())       # so anything else on stdout fails here
        assert reply["id"] == self.last_id, reply
        return reply

    def call(self, tool, fails=False, **arguments):
        result = self.request("tools/call", name=tool, arguments=arguments)["result"]
        text = result["content"][0]["text"]
        assert result.get("isError", False) == fails, text
        return text

    def close(self):
        self.process.stdin.close()
        rest = self.process.stdout.read()
        assert rest == b"", rest
        assert self.process.wait(5) == 0


def expect(part, text):
    assert part in text, f"expected {part!r} in:\n{text}"


def test_session(address):
    host = Host(address)
    client = Client(address)
    assert client.hello["protocolVersion"] == "2025-11-25"
    tools = client.request("tools/list")["result"]["tools"]
    assert [t["name"] for t in tools] == ["read", "edit", "act", "listen", "help"]

    expect("r1 ok", client.call("edit", label="Beat", script="k = track.add('Kick')\nclip.add(k, at=1, len=4bar, notes='1 2.75 | 1 2.5')"))
    expect('t1 "Kick"', client.call("read", q="song"))
    expect("1 2.75 | 1 2.5", client.call("read", q="pat1.notes"))
    expect("r2 undone", client.call("act", script="undo()"))
    expect("empty", client.call("read", q="song"))
    expect("r3 redone", client.call("act", script="redo()"))
    expect("line 2: clip.add: bar 1 '7'", client.call("edit", fails=True, label="Wrong", script="t1.vol = -3\nclip.add(t1, at=1, notes='1 7')"))
    expect("t1.vol=0dB", client.call("read", q="t1.vol"))

    other = Client(address, name="other")
    expect("r4 ok", other.call("edit", label="Quieter", script="t1.vol = -6"))
    expect("other changed this in r4", client.call("edit", fails=True, label="Louder", script="t1.vol = -1", base=3))
    expect("made by other", client.call("act", fails=True, script="undo()"))

    # One client waits while another works, and its connection stays usable.
    waiting = threading.Thread(target=lambda: expect("t1.vol -6dB > -8dB", client.call("read", since=4, wait=20)))
    waiting.start()
    time.sleep(0.3)
    other.call("edit", label="Quieter", script="t1.vol = -8")
    waiting.join(5)
    assert not waiting.is_alive()

    expect("p1 proposed", client.call("edit", label="Idea", script="t1.pan = 20", mode="propose"))
    expect("r6 ok", client.call("act", script="accept(p1)"))

    other.close()
    client.close()
    host.stop()


def test_starting_in_any_order(address):
    client = Client(address)
    assert len(client.request("tools/list")["result"]["tools"]) == 5
    expect("the DAW isn't running", client.call("read", fails=True, q="song"))

    host = Host(address, "--propose-only")
    expect("r0", client.call("read", q="song"))
    expect("proposed instead", client.call("edit", label="Kick", script="track.add('Kick')"))

    # The application goes away in the middle of a call, then comes back.
    threading.Timer(0.5, host.stop).start()
    expect("the DAW closed", client.call("read", fails=True, since=0, wait=20))
    host = Host(address)
    expect("r0", client.call("read", q="song"))
    client.close()
    host.stop()


def test_export(address):
    with tempfile.TemporaryDirectory() as folder:
        host = Host(address, "--exports", folder)
        client = Client(address)
        client.call("edit", label="Bass", script="b = track.add('Bass'); device.add(b, 'bass808'); clip.add(b, at=1, len=2bar, notes='C2@1 | C2@1')")
        heard = client.call("listen", bars="1..3")
        expect('t1 "Bass"', heard)
        expect("level: -", heard)
        expect("exporting " + folder, client.call("act", script="export('Beat.wav', range=1..2, files='both', ending='cut', rate=44100)"))
        deadline = time.time() + 30
        while "% done" in (status := client.call("act", script="exporting()")) and time.time() < deadline:
            time.sleep(0.1)
        finished, *files = status.split("\n")
        assert finished.startswith("finished, 2.0 s long, ") and " LUFS" in finished and [os.path.normpath(f) for f in files] == [os.path.normpath(folder + f) for f in ("/Beat.wav", "/Beat tracks/01 Bass.wav")], status
        assert os.path.getsize(folder + "/Beat.wav") > 44100 * 6 * 60 / 140 * 4 - 10
        expect("can't replace files", client.call("act", fails=True, script="export('Beat.wav')"))
        client.close()
        host.stop()


def test_piped_input(address):
    """All input at once and then its end: everything is still answered."""
    host = Host(address)
    meta = {"io.modelcontextprotocol/protocolVersion": "2026-07-28", "io.modelcontextprotocol/clientCapabilities": {}}
    lines = [json.dumps({"jsonrpc": "2.0", "id": i, "method": "tools/call",
                         "params": {"name": "help", "arguments": {"topic": "notes"}, "_meta": meta}}) for i in range(100)]
    lines.insert(0, "not json")
    done = subprocess.run([BRIDGE, "--socket", address], input="\n".join(lines), capture_output=True, text=True, timeout=20)
    replies = [json.loads(line) for line in done.stdout.splitlines()]
    assert replies[0]["error"]["code"] == -32700
    assert [r["id"] for r in replies[1:]] == list(range(100))
    host.stop()


def measure(address):
    host = Host(address)

    def timed(work, count):
        times = []
        for _ in range(count):
            start = time.perf_counter()
            work()
            times.append((time.perf_counter() - start) * 1000)
        times.sort()
        return f"median {statistics.median(times):.2f} ms, 95% under {times[int(count * .95)]:.2f} ms, longest {times[-1]:.2f} ms"

    client = Client(address)
    tools = client.request("tools/list")["result"]["tools"]
    size = len(json.dumps(tools, separators=(",", ":"), ensure_ascii=False))
    print(f"tool definitions: {size} bytes", {t["name"]: len(json.dumps(t, separators=(",", ":"))) for t in tools})

    def start_and_greet():
        Client(address).close()

    print("daw-mcp start, initialize, exit:", timed(start_and_greet, 50))
    print("ping:", timed(lambda: client.request("ping"), 500))
    print("read song, empty:", timed(lambda: client.call("read", q="song"), 500))
    client.call("edit", label="Track", script="k = track.add('Kick'); clip.add(k, at=1, len=4bar, notes='1 3')")
    print("edit a level:", timed(lambda: client.call("edit", label="Level", script="t1.vol -= 0.1"), 200))
    beat = "k = track.add('Kick'); h = track.add('Hat'); g = track.group('Drums', [k, h])\nclip.add(g, at=1, len=4bar, notes='Kick: 1 2.75 | 1 2.5; Hat(v90): 1..4.5/.5 | %')"
    print("edit, a two-track beat:", timed(lambda: client.call("edit", label="Beat", script=beat), 32))
    print(f"read song, 100 tracks ({len(client.call('read', q='song', max=8000))} characters):", timed(lambda: client.call("read", q="song", max=8000), 50))
    print("edit a level, 100 tracks:", timed(lambda: client.call("edit", label="Level", script="t1.vol += 0.1"), 50))
    print("check a level, 100 tracks:", timed(lambda: client.call("edit", label="Level", script="t1.vol += 0.1", mode="check"), 20))
    client.close()
    host.stop()


def new_address(folder, number):
    if os.name == "nt":
        return rf"\\.\pipe\daw-mcp-test-{uuid.uuid4()}"
    return os.path.join(folder, str(number), "mcp.sock")


tests = [test_session, test_starting_in_any_order, test_export, test_piped_input] + ([measure] if MEASURE else [])

with tempfile.TemporaryDirectory() as folder:
    for number, test in enumerate(tests):
        test(new_address(folder, number))
        print("passed:", test.__name__)
