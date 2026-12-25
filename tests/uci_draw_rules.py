#!/usr/bin/env python3
"""Regression coverage for automatic draw recognition and mate precedence."""
import re
import subprocess
import sys

BIN = sys.argv[1] if len(sys.argv) > 1 else "./fotoday"


def run_search(fen, depth):
    process = subprocess.Popen(
        [BIN], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
        stderr=subprocess.PIPE, text=True, bufsize=1
    )

    def send(command):
        process.stdin.write(command + "\n")
        process.stdin.flush()

    def read_until(prefix):
        lines = []
        while True:
            line = process.stdout.readline()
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
        send("position fen " + fen)
        send(f"go depth {depth}")
        return read_until("bestmove ")
    finally:
        try:
            send("quit")
            process.wait(timeout=3)
        except Exception:
            process.kill()


# White's quiet Qg7 is checkmate. It also makes the halfmove clock reach 100.
# A draw check must not mask the checkmate, in either main search or qsearch.
MATE_AT_THRESHOLD = "7k/8/5KQ1/8/8/8/8/8 w - - 99 50"
for depth in (1, 2):
    output = run_search(MATE_AT_THRESHOLD, depth)
    bestmove = re.search(r"^bestmove (\S+)", output, re.MULTILINE)
    scores = re.findall(r"^info depth \d+.*? score cp (-?\d+)", output, re.MULTILINE)
    if not bestmove or bestmove.group(1) != "g6g7":
        raise AssertionError(
            f"Expected the mating move g6g7 at depth {depth}; got:\n{output}"
        )
    if not scores or int(scores[-1]) < 29000:
        raise AssertionError(
            f"Expected a winning mate score at depth {depth}; got:\n{output}"
        )

# A quiet move that reaches 100 halfmoves without checkmate remains a draw.
DRAW_AT_THRESHOLD = "7k/8/8/8/8/8/8/K7 w - - 99 50"
output = run_search(DRAW_AT_THRESHOLD, 1)
scores = re.findall(r"^info depth \d+.*? score cp (-?\d+)", output, re.MULTILINE)
if not scores or int(scores[-1]) != 0:
    raise AssertionError(f"Expected a draw score at the threshold; got:\n{output}")

# Dead positions: bare kings, one minor piece versus a bare king, and
# bishop-only positions where every bishop occupies the same square color.
INSUFFICIENT_MATERIAL = (
    "7k/8/8/8/8/8/8/K7 w - - 0 1",
    "7k/8/8/8/8/8/8/KB6 w - - 0 1",
    "7k/8/8/8/8/8/8/KN6 w - - 0 1",
    "5b1k/8/8/8/8/8/8/2B4K w - - 0 1",
)
for fen in INSUFFICIENT_MATERIAL:
    output = run_search(fen, 1)
    scores = re.findall(r"^info depth \\d+.*? score cp (-?\\d+)", output, re.MULTILINE)
    if not scores or int(scores[-1]) != 0:
        raise AssertionError(
            f"Expected insufficient material to score as a draw for {fen}; got:\\n{output}"
        )

print("Fifty-move, insufficient-material draws, and checkmate precedence (negamax/qsearch): PASS")
