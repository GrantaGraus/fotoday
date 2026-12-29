#!/usr/bin/env python3
"""Verify incremental Zobrist keys against full recomputation."""
from __future__ import annotations

import subprocess
import sys
from pathlib import Path


def main() -> int:
    if len(sys.argv) != 2:
        raise SystemExit(f"Usage: {Path(sys.argv[0]).name} ENGINE")

    engine = str(Path(sys.argv[1]).resolve())
    commands = [
        "uci",
        "position startpos",
        "hashcheck",
        # Double pawn move, then a legal en-passant capture.
        "position startpos moves e2e4 a7a6 e4e5 d7d5 e5d6",
        "hashcheck",
        # White king-side castling relocates the rook and clears both white rights.
        "position fen r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1 moves e1g1",
        "hashcheck",
        # Quiet promotion changes the piece-square key from pawn to queen.
        "position fen 4k3/P7/8/8/8/8/8/4K3 w - - 0 1 moves a7a8q",
        "hashcheck",
        # Capturing a rook on its home square clears the captured side's right.
        "position fen r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1 moves a1a8",
        "hashcheck",
        # A pinned pawn cannot legally capture en passant; repetition hash must omit that right.
        "position fen k3r3/8/8/3pP3/8/8/8/4K3 w - d6 0 1",
        "hashcheck",
        # A genuinely legal en-passant right must remain in repetition identity.
        "position fen k7/8/8/3pP3/8/8/8/4K3 w - d6 0 1",
        "hashcheck",
        "quit",
    ]

    completed = subprocess.run(
        [engine],
        input="\\n".join(commands) + "\\n",
        text=True,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        timeout=30,
        check=False,
    )
    if completed.returncode != 0:
        print(completed.stdout, file=sys.stderr)
        raise SystemExit(f"Engine exited with status {completed.returncode}")

    checks = [line for line in completed.stdout.splitlines() if "hashcheck" in line]
    if len(checks) != 7 or any("hashcheck ok positions" not in line for line in checks):
        print(completed.stdout, file=sys.stderr)
        raise SystemExit("Incremental hash consistency test failed")

    print("Incremental Zobrist and repetition-hash consistency (normal, capture, EP, castle, promotion, rook-rights): PASS")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
