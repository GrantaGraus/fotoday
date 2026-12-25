#!/usr/bin/env python3
"""Malformed UCI position commands must not mutate the current game."""
import re
import subprocess
import sys

BIN = sys.argv[1] if len(sys.argv) > 1 else "./fotoday"
p = subprocess.Popen(
    [BIN], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
    stderr=subprocess.PIPE, text=True, bufsize=1
)


def send(command):
    p.stdin.write(command + "\n")
    p.stdin.flush()


def read_until(prefix):
    lines = []
    while True:
        line = p.stdout.readline()
        if not line:
            raise RuntimeError(
                f"Engine exited while waiting for {prefix!r}: {''.join(lines)}"
            )
        lines.append(line)
        if line.startswith(prefix):
            return "".join(lines)


try:
    send("uci")
    read_until("uciok")

    # Establish a distinctive legal position containing only the two kings.
    send("position fen 7k/8/8/8/8/8/8/K7 w - - 0 1")

    # The first two moves are legal, but e2e4 is illegal after they are applied.
    send("position startpos moves e2e4 e7e5 e2e4")
    error = read_until("info string position error")
    if "Illegal move in position history" not in error:
        raise AssertionError(f"Expected an illegal-history error; got:\n{error}")

    # The failed command must leave the earlier king-only position intact.
    send("go depth 1")
    output = read_until("bestmove ")
    match = re.search(r"^bestmove ([a-h][1-8][a-h][1-8][qrbn]?)$", output, re.MULTILINE)
    if not match or not match.group(1).startswith("a1"):
        raise AssertionError(
            "Malformed position command changed the live position; "
            f"expected a move from a1, got:\n{output}"
        )
    print("Transactional UCI position parsing: PASS")
finally:
    try:
        send("quit")
        p.wait(timeout=3)
    except Exception:
        p.kill()
