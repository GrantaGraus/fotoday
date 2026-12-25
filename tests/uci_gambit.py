#!/usr/bin/env python3
import subprocess
import sys

BIN = sys.argv[1] if len(sys.argv) > 1 else "./fotoday"
# A constructed queen-bait tactic.  Qb1-a2 can be taken by Qd5xa2,
# after which the white king can recapture the black queen.  This tests a
# genuinely justified offer as well as the permanent mode transitions.
FEN = "7k/8/8/3q4/R7/8/8/KQ6 w - - 0 1"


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
        if "Fotoday found a queen offer" not in first or "bestmove b1a2" not in first:
            raise AssertionError("Expected the tactical queen offer b1a2; got:\n" + first)
        send(p, "position fen " + FEN + " moves b1a2 " + response)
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


# Accept the offer by taking the queen, or decline it with a queen move.
mode_after("d5a2", "ROYAL_ATTACK")
mode_after("d5d6", "ROYAL_FORTRESS")

# The selected mode is permanent after the opponent's response.
def check_persistent_mode(moves, expected):
    p = start()
    try:
        send(p, "uci")
        while p.stdout.readline().strip() != "uciok":
            pass
        send(p, "position fen " + FEN + " moves " + moves)
        send(p, "go depth 1")
        output = read_best(p)
        if expected not in output:
            raise AssertionError(f"Expected persistent {expected}; got:\n{output}")
    finally:
        try:
            send(p, "quit")
            p.wait(timeout=3)
        except Exception:
            p.kill()


check_persistent_mode("b1a2 d5a2 a1a2 h8g7", "ROYAL_ATTACK")
check_persistent_mode("b1a2 d5d6 a4a8 h8g7", "ROYAL_FORTRESS")

# In Fortress, an attacked queen must move out of danger rather than sit en prise.
def check_fortress_queen_safety():
    p = start()
    try:
        send(p, "uci")
        while p.stdout.readline().strip() != "uciok":
            pass
        send(p, "position fen 7k/8/8/8/8/8/6n1/K3Q3 w - - 0 21")
        send(p, "go depth 4")
        output = read_best(p)
        if "ROYAL_FORTRESS" not in output or "bestmove e1" not in output:
            raise AssertionError("Fortress should move its attacked queen off e1; got:\n" + output)
    finally:
        try:
            send(p, "quit")
            p.wait(timeout=3)
        except Exception:
            p.kill()


check_fortress_queen_safety()
check_no_bad_sacrifice()


def check_unbounded_search_still_checks_for_gambits():
    import select

    p = start()
    try:
        send(p, "uci")
        while True:
            line = p.stdout.readline()
            if not line:
                raise RuntimeError("No uciok during unbounded Gambit Hunt test")
            if line.strip() == "uciok":
                break
        send(p, "position fen " + FEN)
        send(p, "go infinite")
        seen_offer = False
        lines = []
        while True:
            ready, _, _ = select.select([p.stdout], [], [], 15)
            if not ready:
                raise TimeoutError(
                    "Unbounded search did not perform a queen-offer scan within 15 seconds"
                )
            line = p.stdout.readline()
            if not line:
                raise RuntimeError("Engine exited before queen-offer scan: " + "".join(lines))
            lines.append(line)
            if "Fotoday found a queen offer" in line:
                seen_offer = True
                send(p, "stop")
                break
        output = "".join(lines) + read_best(p)
        if not seen_offer or "bestmove b1a2" not in output:
            raise AssertionError(
                "Unbounded search should preserve the discovered queen offer when stopped; "
                f"got:\\n{output}"
            )
    finally:
        try:
            send(p, "quit")
            p.wait(timeout=3)
        except Exception:
            p.kill()


check_unbounded_search_still_checks_for_gambits()


def check_timed_search_reserves_time_for_gambits():
    import time

    p = start()
    try:
        send(p, "uci")
        while True:
            line = p.stdout.readline()
            if not line:
                raise RuntimeError("No uciok during timed Gambit Hunt test")
            if line.strip() == "uciok":
                break
        send(p, "position fen " + FEN)
        began = time.monotonic()
        send(p, "go movetime 1000")
        output = read_best(p)
        elapsed = time.monotonic() - began
        if "Fotoday found a queen offer" not in output or "bestmove b1a2" not in output:
            raise AssertionError(
                "Timed Gambit Hunt should use its reserved budget to evaluate the offer; "
                f"got:\\n{output}"
            )
        if elapsed > 2.0:
            raise AssertionError(f"Timed Gambit Hunt exceeded its budget: {elapsed:.2f}s")
    finally:
        try:
            send(p, "quit")
            p.wait(timeout=3)
        except Exception:
            p.kill()


check_timed_search_reserves_time_for_gambits()


def check_node_limited_search_reserves_nodes_for_gambits():
    p = start()
    try:
        send(p, "uci")
        while True:
            line = p.stdout.readline()
            if not line:
                raise RuntimeError("No uciok during node-limited Gambit Hunt test")
            if line.strip() == "uciok":
                break
        send(p, "position fen " + FEN)
        send(p, "go nodes 50000")
        output = read_best(p)
        if "Fotoday found a queen offer" not in output or "bestmove b1a2" not in output:
            raise AssertionError(
                "Node-limited Gambit Hunt should reserve nodes for the queen-offer search; "
                f"got:\\n{output}"
            )
    finally:
        try:
            send(p, "quit")
            p.wait(timeout=3)
        except Exception:
            p.kill()


check_node_limited_search_reserves_nodes_for_gambits()
print("Queen-offer quality, mode transitions, Fortress safety, and timed/node-limited/unbounded Gambit Hunt: PASS")
