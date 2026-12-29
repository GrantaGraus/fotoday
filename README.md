# Fotoday 2.0.0-dev — The Royal Gambiteer

Fotoday is an independent C++17 UCI chess engine built around a distinctive queen-offer strategy. This development branch is preparing the next major release while preserving the MIT-licensed engine and leaving the published **1.0.0** release unchanged.

The current candidate adds a faster search core, per-piece attack bitboards, reversible make/unmake, stronger correctness diagnostics, reproducible benchmarks, and an optional controlled UCI match harness. These are engineering milestones, not a claim that the candidate has reached a particular Elo rating.

Its game plan has three persistent phases:

1. **Gambit Hunt** — during Fotoday's first 20 moves, it searches for a queen move that deliberately allows a legal capture. A candidate must pass a minimum post-acceptance evaluation and an opportunity-cost check against the normal best move. The engine evaluates every legal capture of the offered queen and uses the worst result when judging whether the sacrifice is acceptable.
2. **Royal Attack** — if the opponent accepts a deliberate queen offer, Fotoday switches to this mode for the rest of the game. Its evaluation rewards pressure on enemy pieces, favorable attacker-to-defender ratios, active pieces, and attacks around the opposing king.
3. **Royal Fortress** — if the opponent declines a deliberate offer, or Gambit Hunt expires without one, Fotoday switches to this mode for the rest of the game. Its evaluation rewards defended material and penalizes unsupported or exposed pieces, with additional emphasis on queen safety and king shelter.

The strategic phase is retained across normal UCI position updates, including GUIs that send only a FEN instead of the full move history. A phase change is permanent until the GUI starts a new game with `ucinewgame`.

**Version 1.0.0** is the first major release of The Royal Gambiteer. It establishes the engine's intended three-phase behavior, hardens search and position handling, and includes a regression-tested Linux build. It does not claim a particular Elo rating or perfect chess-rule coverage; the remaining limitations are listed below.

## Legacy 1.0.0 feature set (preserved)

- **Queen-offer search.** Fotoday searches for qualifying queen offers during its first 20 moves. The default post-acceptance search depth is 5, configurable up to 6. Every legal capture of the offered queen is evaluated, and the worst acceptance result is compared with the configured minimum score and opportunity-cost threshold.
- **Search budget for Gambit Hunt.** Timed and node-limited searches reserve part of their budget for queen-offer analysis. Unbounded searches periodically inspect candidates between completed search iterations.
- **Persistent strategic phases.** Accepting a deliberate queen offer selects Royal Attack; declining it selects Royal Fortress. The selected phase survives FEN-only UCI updates and remains locked until `ucinewgame`.
- **Stronger mode evaluations.** Royal Attack puts more weight on attacks against enemy pieces and favorable pressure. Royal Fortress rewards defended material and penalizes unsupported or threatened pieces more strongly. Threat weighting also considers the value of the least valuable attacker.
- **More robust search and UCI handling.** The engine preserves deeper transposition-table entries against shallower replacements, bounds move-history scores, prioritizes checkmate over the 50-move draw threshold, checks the threshold in quiescence search, and extends quiescence with a bounded number of quiet checks.
- **Safer position updates.** Invalid FEN or move-history input no longer leaves the live game position partially changed. FEN validation checks king counts, pawn ranks, castling rights, en-passant state, counters, and field count.
- **Draw recognition.** The search recognizes common insufficient-material cases and threefold repetition when the GUI supplies move history. Repetition identity accounts for whether an en-passant capture is legally available.
- **Regression testing and CI.** The suite checks standard perft positions, queen-offer selection, accepted and declined transitions, phase persistence, the exact 20-move boundary, timed/node-limited/unbounded Gambit Hunt, draw handling, repetition history, FEN validation, and transactional UCI position parsing. GitHub Actions builds the engine with C++17, runs the suite, and builds and verifies a version-labelled Docker image.

## Development match testing

To run a color-balanced UCI screening match and preserve PGNs, CSV results, engine hashes, and machine metadata, install the optional test dependency and follow [docs/MATCH_TESTING.md](docs/MATCH_TESTING.md):

```bash
python -m pip install -r tests/requirements-match.txt
python tests/uci_match.py --engine-a ./fotoday --engine-b /path/to/stockfish --pairs 10 --movetime-ms 250 --hash-mb 128 --threads 1 --out-dir results/fotoday-vs-stockfish
```

The Python chess package is used only by this test harness; it is not linked into or shipped with Fotoday's MIT-licensed C++ engine. Twenty games are an initial screen, not a formal Elo rating.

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

The development UCI handshake identifies the engine as `Fotoday 2.0.0-dev`. `go depth 4` is a quick development check, not a recommended playing-strength setting. Chess GUIs and match managers normally send a clock or `movetime`; Fotoday searches iteratively up to its safety depth limit and uses the supplied time budget. A bare `go` runs until the GUI sends `stop`.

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

These settings make queen offers selective rather than automatic. Fotoday may decline to sacrifice when no candidate passes its configured acceptance and opportunity-cost checks.

## Build the Docker image

The development runtime image is tagged as `fotoday:2.0.0-dev` and includes OCI title, description, and version labels. The published v1.0.0 image/tag remains separate.

```bash
docker build --platform linux/amd64 --build-arg FOTODAY_VERSION=2.0.0-dev -t fotoday:2.0.0-dev .
```

To upload the image through MachinePlay, run the CLI from this directory:

```bash
machineplay login
machineplay upload
```

Do not upload this development build as version `1.0.0` or present it as a stable `2.0.0` release. Wait for the final review, controlled strength testing, and release approval. Keep API tokens private; never paste them into chat or commit them to Git.

## Known limitations

- Fotoday uses a handcrafted evaluation function. It does not include NNUE, tablebases, a mature opening book, or a full static-exchange evaluator.
- Threefold repetition can be detected only from history supplied by the GUI. If a GUI sends only a standalone FEN, occurrences before that FEN are unknowable. Fotoday reports a claimable repetition as a draw score but still returns a legal `bestmove`, because the UCI interface does not provide a draw-claim command.
- Common insufficient-material cases are recognized, but dead-position detection and full draw-claim handling are not exhaustive.
- The move generator passes the included standard perft positions, but those tests are not exhaustive proof of correctness for every legal chess position.
- Royal Attack and Royal Fortress are evaluation preferences, not guarantees. The engine cannot make every enemy move dangerous or make every capture of its pieces impossible; tactical search and opponent choices still matter.
- No 2627 rapid Elo rating is claimed. A defensible rating would require large match sets against calibrated opponents with controlled hardware and time controls.

## Version history

### 2.0.0-dev — 2026-12-29

- Added PVS and same-runner fixed-node benchmark reporting.
- Added incremental occupancy/per-piece bitboards and bitboard-backed attack queries, checked against the mailbox reference.
- Added compact reversible make/unmake for move legality, perft and recursive/root search.
- Added hash/cache/attack differential checks and make/unmake round-trip diagnostics.
- Added an optional color-balanced UCI match runner with PGN, CSV and metadata output.
- This is a development build, not a stable release or an Elo claim.


### 1.0.0 — 2026-12-24

- Established the first major release of Fotoday's Gambit Hunt, Royal Attack, and Royal Fortress strategy.
- Added persistent phase tracking across FEN-only UCI position updates and reserved search time/nodes for queen-offer analysis.
- Improved queen-offer scanning during timed, node-limited, and unbounded searches.
- Strengthened Attack-mode pressure and Fortress-mode material protection, including threat weighting by attacker value.
- Added bounded quiet-check extensions to quiescence search and improved transposition-table and move-history handling.
- Corrected draw/checkmate ordering, added common insufficient-material and threefold-repetition recognition, and normalized en-passant state for repetition identity.
- Hardened FEN validation and transactional UCI position parsing.
- Expanded regression coverage and added Linux C++17 build, test, and versioned Docker-image validation.

### 0.2.0 — 2026-12-23

- Tightened queen-sacrifice evaluation and increased its default tactical search depth.
- Added mode- and clock-aware transposition-table keys.
- Improved Attack pressure and Fortress piece/queen safety evaluation.
- Improved UCI time management and early-stop fallback.
- Added regression coverage for mode persistence, queen safety, timed search, and tactical offer filtering.

### 0.1.1

- Corrected opening phase calculation and added modest opening-development guidance.
- Reported actual selective search depth in UCI output.
- Updated the Codespaces devcontainer to Ubuntu 24.04 with Docker-in-Docker support.
