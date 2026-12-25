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

        # Further FEN-only updates must not send the phase back to Gambit Hunt.
        send(p, "position fen " + reply_fen)
        send(p, "go depth 1")
        later = read_until(p, "bestmove ")
        if expected_mode not in later:
            raise AssertionError(
                f"{expected_mode} must remain locked for the rest of the game; "
                f"got:\n{later}"
            )

        # A new game is the only normal reset back to Gambit Hunt.
        send(p, "ucinewgame")
        send(p, "position startpos")
        send(p, "go depth 1")
        fresh = read_until(p, "bestmove ")
        if "GAMBIT_HUNT" not in fresh:
            raise AssertionError(
                f"ucinewgame should reset the strategy phase; got:\n{fresh}"
            )
    finally:
        try:
            send(p, "quit")
            p.wait(timeout=3)
        except Exception:
            p.kill()


check_fen_only_transition(ACCEPTED_FEN, "ROYAL_ATTACK")
check_fen_only_transition(DECLINED_FEN, "ROYAL_FORTRESS")


def check_move_twenty_boundary():
    # White has completed 19 moves in this FEN. The engine must still examine
    # move 20, and a valid offer must remain pending until Black responds.
    p = subprocess.Popen(
        [BIN], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
        stderr=subprocess.PIPE, text=True, bufsize=1
    )
    opening_at_move_20 = "7k/8/8/3q4/R7/8/8/KQ6 w - - 0 20"
    accepted_after_move_20 = "7k/8/8/8/R7/8/q7/K7 w - - 2 21"
    try:
        send(p, "uci")
        read_until(p, "uciok")
        send(p, "position fen " + opening_at_move_20)
        send(p, "go depth 4")
        offer = read_until(p, "bestmove ")
        if "bestmove b1a2" not in offer or "GAMBIT_HUNT" not in offer:
            raise AssertionError(
                f"Fotoday should still search for an offer on its 20th move; got:\\n{offer}"
            )
        send(p, "position fen " + accepted_after_move_20)
        send(p, "go depth 1")
        followup = read_until(p, "bestmove ")
        if "ROYAL_ATTACK" not in followup:
            raise AssertionError(
                f"Accepted move-20 offer should lock Royal Attack; got:\\n{followup}"
            )
    finally:
        try:
            send(p, "quit")
            p.wait(timeout=3)
        except Exception:
            p.kill()


def check_move_twenty_one_is_too_late():
    p = subprocess.Popen(
        [BIN], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
        stderr=subprocess.PIPE, text=True, bufsize=1
    )
    opening_after_move_20 = "7k/8/8/3q4/R7/8/8/KQ6 w - - 0 21"
    try:
        send(p, "uci")
        read_until(p, "uciok")
        send(p, "position fen " + opening_after_move_20)
        send(p, "go depth 4")
        output = read_until(p, "bestmove ")
        if "ROYAL_FORTRESS" not in output or "Fotoday found a queen offer" in output:
            raise AssertionError(
                f"Fotoday must stop hunting after 20 completed moves; got:\\n{output}"
            )
    finally:
        try:
            send(p, "quit")
            p.wait(timeout=3)
        except Exception:
            p.kill()


check_move_twenty_boundary()
check_move_twenty_one_is_too_late()
print("FEN-only transitions and exact 20-move Gambit Hunt window: PASS")
