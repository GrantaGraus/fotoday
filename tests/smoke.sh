#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
python3 "$ROOT/tests/uci_smoke.py" "$ROOT/fotoday"
python3 "$ROOT/tests/uci_integration.py" "$ROOT/fotoday"
python3 "$ROOT/tests/uci_gambit.py" "$ROOT/fotoday"
python3 "$ROOT/tests/uci_search_limits.py" "$ROOT/fotoday"
python3 "$ROOT/tests/uci_draw_rules.py" "$ROOT/fotoday"
python3 "$ROOT/tests/uci_repetition.py" "$ROOT/fotoday"
python3 "$ROOT/tests/uci_fen_validation.py" "$ROOT/fotoday"
python3 "$ROOT/tests/uci_position_atomic.py" "$ROOT/fotoday"
python3 "$ROOT/tests/uci_mode_fen.py" "$ROOT/fotoday"
bash "$ROOT/tests/perft_positions.sh"
echo "All smoke, protocol, and draw-rule regression tests passed."
