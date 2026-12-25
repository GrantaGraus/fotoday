#!/usr/bin/env python3
"""Check that the engine recognizes a third occurrence, but not the second."""
import subprocess
import sys

BIN = sys.argv[1] if len(sys.argv) > 1 else "./fotoday"
CYCLE = "g1f3 g8f6 f3g1 f6g8"

def run(moves):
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
                raise RuntimeError(f"Engine exited waiting for {prefix!r}: {''.join(lines)}")
            lines.append(line)
            if line.startswith(prefix):
                return "".join(lines)
    try:
        send("uci")
        read_until("uciok")
        send("position startpos moves " + moves)
        send("go depth 2")
        return read_until("bestmove ")
    finally:
        try:
            send("quit")
            p.wait(timeout=3)
        except Exception:
            p.kill()

twice_seen = run(CYCLE)
if "draw by threefold repetition" in twice_seen:
    raise AssertionError("Two occurrences must not yet trigger threefold repetition")

third_occurrence = run(CYCLE + " " + CYCLE)
if "draw by threefold repetition" not in third_occurrence:
    raise AssertionError("Third occurrence was not recognized:\n" + third_occurrence)
if "info depth 0 seldepth 0 score cp 0" not in third_occurrence:
    raise AssertionError("Claimable repetition must be reported as a draw:\n" + third_occurrence)
if "bestmove 0000" in third_occurrence:
    raise AssertionError("Engine must still return a legal UCI move")

print("Threefold repetition history and twofold non-draw handling: PASS")
