#!/usr/bin/env python3
import subprocess
import sys

BIN = sys.argv[1] if len(sys.argv) > 1 else "./fotoday"
BASE = "3r3k/8/8/8/8/8/8/K2Q4 w - - 0 1"


def start_engine():
    return subprocess.Popen([BIN], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, bufsize=1)


def send(p, command):
    p.stdin.write(command + "\n")
    p.stdin.flush()


def wait_bestmove(p):
    lines = []
    while True:
        line = p.stdout.readline()
        if not line:
            raise RuntimeError("Engine exited before bestmove; output was: " + "".join(lines))
        lines.append(line)
        if line.startswith("bestmove "):
            return "".join(lines)


def check_mode(after_moves, expected):
    p = start_engine()
    try:
        send(p, "uci")
        while True:
            line = p.stdout.readline()
            if not line:
                raise RuntimeError("No uciok")
            if line.strip() == "uciok":
                break
        send(p, "position fen " + BASE)
        send(p, "go depth 1")
        wait_bestmove(p)
        send(p, "position fen " + BASE + " moves " + after_moves)
        send(p, "go depth 1")
        output = wait_bestmove(p)
        if expected not in output:
            raise AssertionError(f"Expected {expected} after {after_moves}; got:\n{output}")
        return output
    finally:
        try:
            send(p, "quit")
            p.wait(timeout=3)
        except Exception:
            p.kill()


accepted = check_mode("d1d2 d8d2", "ROYAL_ATTACK")
declined = check_mode("d1d2 h8g7", "ROYAL_FORTRESS")
print("Accepted queen offer -> Royal Attack: PASS")
print("Declined queen offer -> Royal Fortress: PASS")
