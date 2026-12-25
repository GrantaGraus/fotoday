#!/usr/bin/env python3
"""Reject malformed FENs while accepting standard castling/en-passant positions."""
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
            raise RuntimeError(f"Engine exited waiting for {prefix!r}: {''.join(lines)}")
        lines.append(line)
        if line.startswith(prefix):
            return "".join(lines)

try:
    send("uci")
    read_until("uciok")

    invalid_fens = [
        "P3k3/8/8/8/8/8/8/4K3 w - - 0 1",   # pawn on eighth rank\n        "4k3/8/8/8/8/8/8/P3K3 w - - 0 1",   # pawn on first rank
        "4k2k/8/8/8/8/8/8/4K3 w - - 0 1",   # duplicate black king
        "4k3/44/8/8/8/8/8/4K3 w - - 0 1",   # adjacent empty-square counts
        "4k3/8/8/8/8/8/8/4K3 w KK - 0 1",  # duplicate castling right
        "4k3/8/8/8/8/8/8/4K3 w K - 0 1",   # castling right without rook
        "4k3/8/8/8/8/8/8/4K3 w - e3 0 1",  # wrong en-passant rank
        "4k3/8/8/8/8/8/8/4K3 w - e6 0 1",  # missing pawn behind EP square
        "4k3/8/8/8/8/8/8/4K3 w - - 0 0",   # invalid fullmove counter
        "4k3/8/8/8/8/8/8/4K3 w - - 0 1 extra", # extra FEN field
        "8/8/8/8/8/8/8/4Kk2 w - - 0 1",    # adjacent kings
    ]
    for fen in invalid_fens:
        send("position fen " + fen)
        error = read_until("info string position error:")
        if "position error:" not in error:
            raise AssertionError(f"FEN was not rejected: {fen}\n{error}")

    # Valid orthodox castling rights and a coherent en-passant target remain accepted.
    send("position fen r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1")
    send("perft 1")
    castle_output = read_until("info string perft")
    if "perft depth 1 nodes " not in castle_output:
        raise AssertionError(castle_output)

    send("position fen 4k3/8/8/3pP3/8/8/8/4K3 w - d6 0 1")
    send("perft 1")
    ep_output = read_until("info string perft")
    if "perft depth 1 nodes " not in ep_output:
        raise AssertionError(ep_output)

    # A failed position command must not corrupt the current position.
    send("position startpos")
    send("perft 1")
    if "perft depth 1 nodes 20" not in read_until("info string perft"):
        raise AssertionError("Position did not recover after invalid FEN")

    print("FEN structure, king counts, castling consistency, en passant, counters, and recovery: PASS")
finally:
    try:
        send("quit")
        p.wait(timeout=3)
    except Exception:
        p.kill()
