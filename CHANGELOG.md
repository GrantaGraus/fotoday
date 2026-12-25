# Changelog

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
