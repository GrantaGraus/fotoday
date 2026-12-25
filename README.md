# Fotoday 0.2.0 — The Royal Gambiteer

Fotoday is an experimental C++17 UCI chess engine built around a distinctive queen-offer strategy. Its identity is expressed through three persistent phases:

1. **Gambit Hunt** — during Fotoday's first 20 moves, it looks for a queen move that deliberately allows a legal capture. It does not offer the queen merely because it can be taken: it searches the resulting position after the opponent's best available queen capture and only accepts offers that pass both a minimum evaluation and an opportunity-cost test.
2. **Royal Attack** — if the opponent accepts an identified queen offer, Fotoday enters this mode for the rest of the game. Its evaluation gives additional weight to pressure on enemy pieces, active pieces, and attacks around the opposing king.
3. **Royal Fortress** — if the opponent declines an identified offer, or Fotoday reaches its move limit without a qualifying offer, it enters this mode for the rest of the game. Its evaluation places greater emphasis on defended material, loose pieces, queen safety, and king shelter.

The goal is a recognizably ambitious gambit-seeking engine that becomes either relentless after acceptance or structurally careful after refusal. The modes are strategic preferences, not permission to ignore tactics: the ordinary search still evaluates legal moves and tactical consequences.

**Status:** 0.2.0 is a stronger and more carefully tested prototype, not a 2627-Elo engine and not yet a tournament-strength release. The target rating is an aspiration that must be demonstrated through large, controlled match sets; no rating is claimed here.

## What's improved in 0.2.0

- **Safer queen offers.** The default post-acceptance search is increased from depth 3 to depth 5 (configurable up to 6). Fotoday checks every legal opponent capture of the offered queen and judges the worst result for itself. The default acceptance floor is tightened from -750 to -200 centipawns, and the maximum opportunity cost is tightened from 450 to 250 centipawns.
- **Mode-aware transposition table.** Search entries are now keyed by strategic mode, engine color, and the half-move clock as well as the board position. A score from Gambit Hunt can no longer be reused as if it came from Royal Attack or Royal Fortress.
- **More meaningful strategic evaluation.** Added piece-threat accounting, a stronger Fortress penalty for exposed material and threatened queens, more detailed Attack pressure, rook-file activity, bishop-pair value, and basic isolated/doubled-pawn terms.
- **Safer search reductions.** Late-move reductions no longer reduce quiet moves that give check.
- **Correct UCI time behavior.** Clock- and movetime-based searches may iterate up to depth 64 and stop at the time budget instead of silently stopping at the old default depth 6. A bare `go` searches until `stop`, and an early stop still returns a legal fallback move.
- **Expanded regression tests.** The suite checks standard perft positions, the queen-offer gate, accepted and declined responses, persistent modes, an exposed-queen Fortress position, timed search, and early-stop behavior.

## Unreleased development changes

The `development/1.0.0` branch currently includes these fixes on top of 0.2.0:

- Checkmate now takes priority over the 50-move draw threshold, and the threshold is checked in both the main search and quiescence search.
- Common insufficient-material positions are scored as draws, including bare kings, a lone bishop or knight versus a king, and bishop-only positions where all bishops occupy the same square color.
- Transposition-table replacement preserves deeper entries when a shallower search reaches the same table slot.
- Quiet-move history scores are bounded, and en-passant captures are excluded from the killer-move heuristic.
- UCI `position` commands are parsed transactionally: an invalid FEN or move history leaves the previous position intact.
- Gambit Hunt now retains part of timed and node-limited search budgets for queen-offer analysis; unbounded searches periodically inspect offers between completed iterations.
- The phase is preserved when GUIs send FEN-only updates. A deliberate queen offer is resolved after the opponent's reply, and Attack/Fortress remains locked until `ucinewgame`.
- Royal Attack gives more weight to pressure on every enemy piece and to favorable attacks. Royal Fortress rewards defended material and penalizes unsupported or exposed pieces more strongly.
- Regression tests cover FEN-only transitions, the exact 20-move boundary, unbounded Gambit Hunt, and the earlier draw/parser cases. GitHub Actions builds and tests on Linux with C++17.

This is development work, not a 1.0.0 release declaration. Additional rules coverage, strength testing, and release validation remain outstanding.

## Build and test

Requirements: a C++17 compiler, GNU Make, and pthreads.

```bash
make clean
make
make test
```

The test suite should end with:

```text
All smoke, protocol, and draw-rule regression tests passed.
```

## Run as a UCI engine

```bash
./fotoday
```

Example commands:

```text
uci
isready
position startpos
go depth 4
```

`go depth 4` is a quick development check, not a recommended playing-strength setting. Chess GUIs and match managers normally send a clock or `movetime`; Fotoday now searches iteratively up to its safety depth limit and uses the supplied time budget. A bare `go` runs until the GUI sends `stop`.

The engine also accepts the diagnostic `perft` command used by the tests:

```text
position startpos
perft 1
perft 2
perft 3
```

Expected start-position counts are 20, 400, and 8902.

## UCI options

| Option | Default | Meaning |
|---|---:|---|
| `GambitMaxMove` | 20 | Maximum number of Fotoday moves spent in Gambit Hunt. |
| `GambitMinScore` | -200 | Minimum score, in centipawns, after the opponent's best legal capture of the offered queen. Higher is more conservative. |
| `GambitOpportunityCost` | 250 | Maximum allowed score gap between a qualifying queen offer and the normal best move, in centipawns. Lower is more conservative. |
| `SacrificeSearchDepth` | 5 | Search depth after the queen is accepted; configurable from 1 to 6. |

Example:

```text
setoption name GambitMaxMove value 20
setoption name GambitMinScore value -200
setoption name GambitOpportunityCost value 250
setoption name SacrificeSearchDepth value 5
```

These are deliberately more conservative defaults than 0.1.1. Fotoday may offer its queen less often, but the intention is to reject obviously unsound offers rather than sacrifice simply to satisfy a theme.

## Build the Docker image

The MachinePlay upload flow builds the Dockerfile in the current project directory. You can pre-build and verify it in an environment with Docker available:

```bash
docker build --platform linux/amd64 -t fotoday:0.2.0 .
```

Then use the MachinePlay CLI from this directory:

```bash
machineplay login
machineplay upload
```

At the prompts, press Enter to accept the lowercase engine name `fotoday`, and enter a new version label such as `0.2.0`. MachinePlay's CLI may change while its service is in early access, so follow the live prompts. Keep API tokens private; never paste them into chat or commit them to Git.

## Known limitations

- This is still a home-built alpha engine with a handcrafted evaluation function. It does not use NNUE, tablebases, or a mature opening book.
- Threefold repetition detection and complete draw-claim handling are not fully implemented. Common insufficient-material cases are recognized, but dead-position detection is not yet exhaustive.
- The move generator has passed the included standard perft positions, but that is not exhaustive proof of correctness for every legal chess position.
- The strategic mode evaluations are heuristics. A mode label confirms which evaluation profile is active; it does not prove that every move is tactically sound or that the engine behaves perfectly aggressively/defensively.
- No 2627 rapid Elo level is claimed. Establishing that would require thousands of games against calibrated opponents, fixed hardware/time controls, confidence intervals, and further search/evaluation work.

## Version history

### 0.2.0

- Tightened queen-sacrifice evaluation and increased its default tactical search depth.
- Added mode- and clock-aware transposition-table keys.
- Improved Attack pressure and Fortress piece/queen safety evaluation.
- Improved UCI time management and early-stop fallback.
- Added regression coverage for mode persistence, queen safety, timed search, and tactical offer filtering.

### 0.1.1

- Corrected opening phase calculation and added modest opening-development guidance.
- Reported actual selective search depth in UCI output.
- Updated the Codespaces devcontainer to Ubuntu 24.04 with Docker-in-Docker support.
