# Fotoday 1.0.0 — Preliminary Match Notes

## Reported pilot results

The project owner reports the following preliminary matches for Fotoday 1.0.0:

| Opponent description | Wins | Draws | Losses | Games | Score |
|---|---:|---:|---:|---:|---:|
| Stockfish configured/described in the 1,300s | 9 | 0 | 3 | 12 | 75.0% |
| Stockfish configured/described in the 1,400s | 3 | 2 | 3 | 8 | 50.0% |
| **Combined** | **12** | **2** | **6** | **20** | **65.0%** |

Fotoday scored 13 of 20 available points.

## Illustrative Elo calculation

For a score fraction (p), the conventional Elo performance difference against a single established opponent pool is:

`D = 400 log10(p / (1 - p))`

At a combined score of 65%, this is approximately **+107 Elo** relative to the weighted average opponent rating.

For illustration only, if the first opponent's effective rating were 1,350 and the second's were 1,450, the 12:8 game-weighted opponent rating would be 1,390. The implied performance estimate would then be approximately **1,497 Elo**.

This makes the owner's preliminary estimate of approximately 1,480 Elo plausible, but the exact opponent ratings have not been supplied. The Stockfish levels/descriptions must not be assumed to be calibrated ratings on a common rating list.

## Important limitations

This is a small pilot sample, not a formal rating:

- Only 20 games were reported.
- The exact opponent ratings and how those ratings were assigned are unknown.
- The Stockfish version, strength-limit settings, hardware and time control are unknown.
- Opening selection, color balance and whether opponents were configured identically across games are unknown.
- No PGNs or tournament-manager logs have been attached to this note.
- A 20-game result has substantial statistical uncertainty; it cannot support a narrow rating interval or a public rating claim.

The per-opponent samples are also small. The 75% score against the lower-rated setting and 50% against the higher-rated setting are encouraging observations, not stable estimates.

## How to use this baseline

Treat **approximately 1,480–1,500 Elo as an informal working hypothesis only**. Do not use it as a calibrated anchor for claims about a rating list.

For future comparisons, keep the same opponent binaries, UCI strength settings, hardware, time control, opening set and color allocation. Save every PGN and record all engine options. Use a larger balanced match and a declared rating method to estimate strength and uncertainty.

The next benchmark should compare the exact 1.0.0 release binary with the Fotoday 2.0.0 candidate under identical conditions. The initial PVS change must not be credited with any Elo gain until that match has been run.
