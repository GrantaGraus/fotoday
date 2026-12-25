#!/usr/bin/env python3
"""Check time-managed UCI search and legal fallback when stopped early."""
import re
import subprocess
import sys
import time

BIN = sys.argv[1] if len(sys.argv) > 1 else "./fotoday"


def start():
    return subprocess.Popen(
        [BIN], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
        stderr=subprocess.PIPE, text=True, bufsize=1
    )


def send(p, command):
    p.stdin.write(command + "\n")
    p.stdin.flush()


def read_until(p, prefix):
    lines = []
    while True:
        line = p.stdout.readline()
        if not line:
            raise RuntimeError(f"Engine closed while waiting for {prefix!r}: {''.join(lines)}")
        lines.append(line)
        if line.startswith(prefix):
            return "".join(lines)


p = start()
try:
    send(p, "uci")
    read_until(p, "uciok")
    send(p, "position startpos")
    started = time.monotonic()
    send(p, "go movetime 250")
    timed = read_until(p, "bestmove ")
    elapsed = time.monotonic() - started
    assert re.search(r"bestmove [a-h][1-8][a-h][1-8][qrbn]?", timed), timed
    depths = [int(x) for x in re.findall(r"^info depth (\d+)", timed, re.MULTILINE)]
    assert depths and max(depths) >= 1, timed
    assert elapsed < 2.0, f"movetime 250ms took {elapsed:.2f}s"

    send(p, "ucinewgame")
    send(p, "position startpos")
    send(p, "go nodes 1500")
    node_limited = read_until(p, "bestmove ")
    assert re.search(r"bestmove [a-h][1-8][a-h][1-8][qrbn]?", node_limited), node_limited

    send(p, "ucinewgame")
    send(p, "position startpos")
    send(p, "go")  # no limits means search until stop
    time.sleep(0.03)
    send(p, "stop")
    stopped = read_until(p, "bestmove ")
    assert re.search(r"bestmove (?!0000)[a-h][1-8][a-h][1-8][qrbn]?", stopped), stopped
    print("Timed UCI search and legal early-stop fallback: PASS")
finally:
    try:
        send(p, "quit")
        p.wait(timeout=3)
    except Exception:
        p.kill()
