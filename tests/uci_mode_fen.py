#!/usr/bin/env python3
"""Strategic phase must survive GUI updates that send FEN without move history."""
import subprocess
import sys

BIN = sys.argv[1] if len(sys.argv) > 1 else "./fotoday"
OPENING = "7k/8/8/3q4/R7/8/8/KQ6 w - - 0 1"
ACCEPTED_FEN = "7k/8/8/8/R7/8/q7/K7 w - - 0 2"
DECLINED_FEN = "7k/8/3q4/8/R7/8/Q7/K7 w - - 1 2"


def send(p, command):
    p.stdin.write(command + "\n")
    p.stdin.flush()


def read_until(p, prefix):
    lines = []
    while True:
        line = p.stdout.readline()
        if not line:
            raise RuntimeError(
                f"Engine exited waiting for {prefix!r}: {''.join(lines)}"
            )
        lines.append(line)
        if line.startswith(prefix):
            return "".join(lines)


def check_fen_only_transition(reply_fen, expected_mode):
    p = subprocess.Popen(
        [BIN], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
        stderr=subprocess.PIPE, text=True, bufsize=1
    )
    try:
        send(p, "uci")
        read_until(p, "uciok")
        send(p, "position fen " + OPENING)
        send(p, "go depth 4")
        offer = read_until(p, "bestmove ")
        if "bestmove b1a2" not in offer or "queen offer" not in offer:
            raise AssertionError(f"Expected the qualifying queen offer; got:\n{offer}")

        # Deliberately omit the original moves list, as many GUIs do.
        send(p, "position fen " + reply_fen)
        send(p, "go depth 1")
        followup = read_until(p, "bestmove ")
        if expected_mode not in followup:
            raise AssertionError(
                f"Expected persistent {expected_mode} from a FEN-only update; "
                f"got:\n{followup}"
            )
    finally:
        try:
            send(p, "quit")
            p.wait(timeout=3)
        except Exception:
            p.kill()


check_fen_only_transition(ACCEPTED_FEN, "ROYAL_ATTACK")
check_fen_only_transition(DECLINED_FEN, "ROYAL_FORTRESS")
print("FEN-only accepted/declined mode persistence: PASS")
