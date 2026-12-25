#!/usr/bin/env python3
"""Two phones on one Linux PC: hosts and joiners with Road Rash's traffic, on the online code the Android app uses.

    tests/oknative/run.py RRSIM

The room server is a local stand-in; nothing leaves this PC. All cases run at once, in about half a minute.
"""
from concurrent.futures import ThreadPoolExecutor
import fcntl
import os
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
import time

HERE = Path(__file__).resolve().parent
RRSIM = str(Path(sys.argv[1]).resolve())

# name, settings for both, for the host, for the joiner, joiners, joiner's exit code, words its output must hold
CASES = [
    # one only: phones have the search port to themselves
    ("LAN, password", {"LAN": "1"}, {"OKN_PASSWORD": "chain"}, {"OKN_PASSWORD": "chain"}, 1, 0, "(pw)"),
    ("direct", {}, {}, {}, 1, 0, "RESULT ok"),
    ("direct, lobby connects first", {}, {}, {"OKN_PASSWORD": ""}, 1, 0, "join status 1"),
    ("another phone at the host's address", {"DECOY": "1"}, {}, {"OKN_PASSWORD": ""}, 1, 0, "join status 1"),
    ("password", {}, {"OKN_PASSWORD": "chain"}, {"OKN_PASSWORD": "chain"}, 1, 0, "join status 1"),
    ("wrong, then right", {}, {"OKN_PASSWORD": "chain"}, {"OKN_PASSWORD": "club", "OKN_PASSWORD2": "chain"}, 1, 0, "join status -1"),
    ("wrong password", {}, {"OKN_PASSWORD": "chain"}, {"OKN_PASSWORD": "club"}, 1, 3, "join status -1"),
    ("locked race, no password", {}, {"OKN_PASSWORD": "chain"}, {}, 1, 1, "RESULT fail"),
    ("second race in one session", {}, {"RRSIM_PREHOST": "first"}, {}, 1, 0, "RESULT ok"),
    ("relay", {"OKN_RELAY": "1"}, {}, {}, 1, 0, "RESULT ok"),
    ("relay, password", {"OKN_RELAY": "1"}, {"OKN_PASSWORD": "chain"}, {"OKN_PASSWORD": "chain"}, 1, 0, "join status 1"),
    ("seven joiners", {}, {"RRSIM_PLAYERS": "7"}, {}, 7, 0, "RESULT ok"),
    ("three joiners on the relay", {"OKN_RELAY": "1"}, {"RRSIM_PLAYERS": "3"}, {}, 3, 0, "RESULT ok"),
]


def free_port():
    with socket.socket() as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


def start(settings, *arguments):
    return subprocess.Popen([RRSIM, *arguments], env={**os.environ, **settings}, text=True,
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT)


def run(index):
    if "LAN" not in CASES[index][1]:
        return play(index)
    with open(Path(tempfile.gettempdir()) / "rr95-oknative-lan.lock", "w") as lock:   # against a second run of this script
        fcntl.flock(lock, fcntl.LOCK_EX)
        return play(index)


def play(index):
    name, both, host, joiner, joiners, want, words = CASES[index]
    port, server, decoy, extra = free_port(), None, None, []
    if "DECOY" in both:   # hosts a race of its own that this server does not know; it answers first
        decoy = start({"OKN_SERVER": f"http://127.0.0.1:{free_port()}"}, "host", "decoy", "18")
        for line in decoy.stdout:
            if "on port" in line:
                extra = ["--decoy", "127.0.0.1:" + line.split()[-1]]
                break
    if "LAN" not in both:
        server = subprocess.Popen([sys.executable, str(HERE / "rdv_standin.py"), "--port", str(port), *extra],
                                  stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        both = {**both, "OKN_SERVER": f"http://127.0.0.1:{port}"}
        time.sleep(1.5)
    race = f"race{index}x"
    began = time.monotonic()
    hosting = start({**both, **host}, "host", race, "18")
    time.sleep(0.5)
    joining = [start({**both, **joiner}, "join", "14", race) for _ in range(joiners)]
    results = []
    try:
        for process in joining:
            results.append((process.communicate(timeout=45)[0], process.returncode))
        hosting_text = hosting.communicate(timeout=45)[0]
    finally:
        for process in [hosting, *joining, *([server] if server else []), *([decoy] if decoy else [])]:
            if process.poll() is None:
                process.kill()
    good = all(code == want and words in text for text, code in results) and (want or hosting.returncode == 0)
    good = good and "SUMMARY:" not in hosting_text + "".join(text for text, _ in results)   # a sanitizer's report
    report = f"{'ok  ' if good else 'FAIL'} {name} ({time.monotonic() - began:.1f} s)"
    if not good or "-v" in sys.argv:
        report += "\n--- host\n" + hosting_text + "".join("--- joiner\n" + text for text, _ in results)
    print(report, flush=True)
    return bool(good)


with ThreadPoolExecutor(len(CASES)) as pool:
    passed = list(pool.map(run, range(len(CASES))))
print(f"{sum(passed)} of {len(passed)} passed")
sys.exit(0 if all(passed) else 1)
