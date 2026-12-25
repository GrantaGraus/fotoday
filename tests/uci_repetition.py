#!/usr/bin/env python3
"""Check threefold repetition, twofold handling, and FIDE en-passant identity."""
import subprocess
import sys

BIN = sys.argv[1] if len(sys.argv) > 1 else "./fotoday"
CYCLE = "g1f3 g8f6 f3g1 f6g8"


def run(position_command):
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
                    f"Engine exited waiting for {prefix!r}: {''.join(lines)}"
                )
            lines.append(line)
            if line.startswith(prefix):
                return "".join(lines)

    try:
        send("uci")
        read_until("uciok")
        send(position_command)
        send("go depth 2")
        return read_until("bestmove ")
    finally:
        try:
            send("quit")
            p.wait(timeout=3)
        except Exception:
            p.kill()


twice_seen = run("position startpos moves " + CYCLE)
if "draw by threefold repetition" in twice_seen:
    raise AssertionError("Two occurrences must not yet trigger threefold repetition")

third_occurrence = run("position startpos moves " + CYCLE + " " + CYCLE)
if "draw by threefold repetition" not in third_occurrence:
    raise AssertionError("Third occurrence was not recognized:\n" + third_occurrence)
if "info depth 0 seldepth 0 score cp 0" not in third_occurrence:
    raise AssertionError("Claimable repetition must be reported as a draw:\n" + third_occurrence)
if "bestmove 0000" in third_occurrence:
    raise AssertionError("Engine must still return a legal UCI move")

# No black pawn can capture en passant after e2-e4 here, so the EP target
# must not make the resulting position different for repetition purposes.
no_ep_capture_history = (
    "position fen 4k3/8/8/8/8/8/4P3/4K3 w - - 0 1 moves "
    "e2e4 e8d8 e1d1 d8e8 d1e1 e8d8 e1d1 d8e8 d1e1"
)
normalized_ep = run(no_ep_capture_history)
if "draw by threefold repetition" not in normalized_ep:
    raise AssertionError(
        "A non-capturable en-passant square must be normalized:\n" + normalized_ep
    )

# Here d4xe3 en passant is legal after e2-e4; that legal move must distinguish
# the first occurrence from later otherwise-identical boards.
legal_ep_history = (
    "position fen 4k3/8/8/8/3p4/8/4P3/4K3 w - - 0 1 moves "
    "e2e4 e8d8 e1d1 d8e8 d1e1 e8d8 e1d1 d8e8 d1e1"
)
legal_ep_distinct = run(legal_ep_history)
if "draw by threefold repetition" in legal_ep_distinct:
    raise AssertionError(
        "A legally available en-passant capture must distinguish positions"
    )

print("Threefold repetition, twofold handling, and en-passant position identity: PASS")
