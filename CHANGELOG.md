# Changelog

## Unreleased

- Added threefold-repetition detection using the position history supplied by UCI move lists, including a root-position draw score; the engine continues to emit a legal UCI best move.
- Extended quiescence search with a bounded allowance for quiet checking moves.
- Tightened FEN validation for exact king counts, promotion-rank pawns, duplicate or board-inconsistent castling rights, en-passant consistency, adjacent kings, move counters, and extra fields.
- Made Royal Attack target pressure and Royal Fortress exposure weighting more sensitive to the cheapest attacking piece rather than relying only on raw attacker counts.
- Added regression tests for repetition history and malformed/valid FEN edge cases.

## 1.0.0 — 2026-12-24

- Established the first major release of Fotoday's three-phase strategy: Gambit Hunt, Royal Attack, and Royal Fortress.
- Kept Gambit Hunt active through Fotoday's first 20 moves and reserved part of timed and node-limited search budgets for queen-offer evaluation.
- Added periodic queen-offer scans during unbounded UCI searches.
- Preserved the selected strategic phase across FEN-only UCI position updates; Attack and Fortress remain locked until `ucinewgame`.
- Strengthened Attack-mode scoring for enemy-piece pressure and favorable attacker-to-defender ratios.
- Strengthened Fortress-mode scoring for defended material and penalties on unsupported or threatened pieces.
- Corrected checkmate precedence at the 50-move threshold and applied the draw check in quiescence search.
- Added recognition for common insufficient-material positions.
- Improved transposition-table replacement, bounded move-history scoring, and made UCI position parsing transactional.
- Expanded regression coverage for mode transitions, the 20-move boundary, timed/node-limited/unbounded Gambit Hunt, draw rules, and malformed position commands.
- Added Linux C++17 GitHub Actions build and test validation.

## 0.2.0 — 2026-12-23

- Tightened the queen-offer acceptance floor and opportunity-cost guard.
- Increased default sacrifice search depth to 5, with a configurable maximum of 6.
- Keyed transposition-table entries by game mode, engine color, and half-move clock.
- Improved Attack-mode pressure scoring and Fortress-mode loose-piece / queen-safety penalties.
- Added basic doubled/isolated-pawn, bishop-pair, rook-file, and king-shelter evaluation terms.
- Prevented late-move reductions from being applied to quiet checking moves.
- Corrected timed UCI searches so clock-based games can search beyond depth 6.
- Added a legal fallback move when a search is stopped before its first iteration completes.
- Expanded the smoke suite with sacrifice quality, persistent-mode, Fortress queen-safety, timed-search, and early-stop tests.

## 0.1.1

- Corrected opening-phase evaluation and reported actual selective search depth.
