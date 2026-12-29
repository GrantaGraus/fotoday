#!/usr/bin/env python3
"""Verify hashes, attack caches and reversible move round-trips."""
from __future__ import annotations

import subprocess
import sys
from pathlib import Path


def main() -> int:
    if len(sys.argv) != 2:
        raise SystemExit(f"Usage: {Path(sys.argv[0]).name} ENGINE")

    engine = str(Path(sys.argv[1]).resolve())
    process = subprocess.Popen(
        [engine],
        stdin=subprocess.PIPE,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        text=True,
        bufsize=1,
    )
    assert process.stdin is not None
    assert process.stdout is not None

    def send(command: str) -> None:
        process.stdin.write(command + "\n")
        process.stdin.flush()

    def read_until(prefix: str) -> list[str]:
        seen: list[str] = []
        while True:
            line = process.stdout.readline()
            if not line:
                raise RuntimeError("Engine exited unexpectedly: " + "".join(seen))
            seen.append(line.rstrip("\r\n"))
            if seen[-1].startswith(prefix):
                return seen

    positions = [
        ("position startpos", "initial position"),
        # Double pawn move, then a legal en-passant capture.
        ("position startpos moves e2e4 a7a6 e4e5 d7d5 e5d6", "en-passant capture"),
        # White king-side castling relocates the rook and clears both white rights.
        ("position fen r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1 moves e1g1", "white king-side castling"),
        ("position fen r3k2r/8/8/8/8/8/8/R3K2R b KQkq - 0 1 moves e8c8", "black queen-side castling"),
        # Quiet promotion changes the piece-square key from pawn to queen.
        ("position fen 4k3/P7/8/8/8/8/8/4K3 w - - 0 1 moves a7a8q", "promotion"),
        # Capturing a rook on its home square clears the captured side's right.
        ("position fen r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1 moves a1a8", "rook-right capture"),
        # A pinned pawn cannot legally capture en passant; repetition hash omits that right.
        ("position fen k3r3/8/8/3pP3/8/8/8/4K3 w - d6 0 1", "pinned en-passant right"),
        # A genuinely legal en-passant right remains in repetition identity.
        ("position fen k7/8/8/3pP3/8/8/8/4K3 w - d6 0 1", "legal en-passant right"),
    ]

    try:
        send("uci")
        read_until("uciok")
        for position_command, label in positions:
            send(position_command)
            send("hashcheck")
            output = read_until("info string hashcheck")
            if any("position error:" in line for line in output):
                raise RuntimeError(f"Position setup failed for {label}: {output}")
            diagnostic = output[-1]
            if "hashcheck ok positions" not in diagnostic:
                raise RuntimeError(f"Hash consistency failed for {label}: {output}")
        print("Incremental hashes, occupancy/per-piece bitboards, attack differential and make/unmake round-trips (normal, capture, EP, castle, promotion, rook-rights): PASS")
        return 0
    finally:
        try:
            send("quit")
            process.wait(timeout=3)
        except Exception:
            process.kill()
            process.wait()


if __name__ == "__main__":
    raise SystemExit(main())
