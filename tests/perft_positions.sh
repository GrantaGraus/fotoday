#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$(cat <<'CMDS' | "$ROOT/fotoday"
position startpos
perft 4
position fen r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1
perft 1
perft 2
perft 3
position fen 8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1
perft 1
perft 2
perft 3
perft 4
position fen r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1
perft 1
perft 2
perft 3
position fen rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8
perft 1
perft 2
perft 3
position fen r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10
perft 1
perft 2
perft 3
quit
CMDS
)"
for expected in \
  'perft depth 4 nodes 197281' \
  'perft depth 1 nodes 48' \
  'perft depth 2 nodes 2039' \
  'perft depth 3 nodes 97862' \
  'perft depth 1 nodes 14' \
  'perft depth 2 nodes 191' \
  'perft depth 3 nodes 2812' \
  'perft depth 4 nodes 43238' \
  'perft depth 1 nodes 6' \
  'perft depth 2 nodes 264' \
  'perft depth 3 nodes 9467' \
  'perft depth 1 nodes 44' \
  'perft depth 2 nodes 1486' \
  'perft depth 3 nodes 62379' \
  'perft depth 1 nodes 46' \
  'perft depth 2 nodes 2079' \
  'perft depth 3 nodes 89890'; do
  grep -Fq "$expected" <<<"$OUT" || { echo "Missing expected perft result: $expected" >&2; echo "$OUT"; exit 1; }
done
echo "Standard perft positions (start, castling, en passant, promotions, pins and checks): PASS"
