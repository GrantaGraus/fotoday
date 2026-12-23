#!/usr/bin/env python3
import subprocess
import sys

BIN = sys.argv[1] if len(sys.argv) > 1 else "./fotoday"
# A deliberately constructed tactical test position: the queen can be offered
# on e4, where the d5-pawn can take it; the g3-knight gives Fotoday tactical
# compensation. This tests the offer detector, not playing strength.
FEN = "3q3k/pp6/8/3p2b1/8/6N1/8/K2RQ3 w - - 0 1"


def start():
    return subprocess.Popen([BIN], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, bufsize=1)


def send(p, text):
    p.stdin.write(text + "\n")
    p.stdin.flush()


def read_best(p):
    lines = []
    while True:
        line = p.stdout.readline()
        if not line:
            raise RuntimeError("Engine closed before bestmove: " + "".join(lines))
        lines.append(line)
        if line.startswith("bestmove "):
            return "".join(lines)


def mode_after(response, expected):
    p = start()
    try:
        send(p, "uci")
        while True:
            line = p.stdout.readline()
            if not line:
                raise RuntimeError("No uciok")
            if line.strip() == "uciok":
                break
        send(p, "position fen " + FEN)
        send(p, "go depth 4")
        first = read_best(p)
        if "Fotoday found a queen offer" not in first or "bestmove e1e4" not in first:
            raise AssertionError("Expected the tactical queen offer e1e4; got:\n" + first)
        send(p, "position fen " + FEN + " moves e1e4 " + response)
        send(p, "go depth 1")
        followup = read_best(p)
        if expected not in followup:
            raise AssertionError(f"Expected {expected} after response {response}; got:\n{followup}")
    finally:
        try:
            send(p, "quit")
            p.wait(timeout=3)
        except Exception:
            p.kill()


# Do not offer the queen when a clearly superior ordinary move is available.
def check_no_bad_sacrifice():
    p = start()
    try:
        send(p, "uci")
        while True:
            line = p.stdout.readline()
            if not line:
                raise RuntimeError("No uciok")
            if line.strip() == "uciok":
                break
        # White can simply take the black rook on d8; the queen offer is much worse.
        send(p, "position fen 3r3k/8/8/8/8/8/8/K2RQ3 w - - 0 1")
        send(p, "go depth 3")
        output = read_best(p)
        if "Fotoday found a queen offer" in output or "bestmove d1d8" not in output:
            raise AssertionError("Fotoday should prefer the winning rook capture; got:\n" + output)
    finally:
        try:
            send(p, "quit")
            p.wait(timeout=3)
        except Exception:
            p.kill()


# Accept the offer by taking the queen, or decline it with a pawn move.
mode_after("d5e4", "ROYAL_ATTACK")
mode_after("d5d4", "ROYAL_FORTRESS")
check_no_bad_sacrifice()
print("Queen-offer detection, persistent modes, and bad-sacrifice guard: PASS")
