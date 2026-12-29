# Fotoday Strength-Testing Protocol

This document defines how to measure Fotoday changes without confusing search speed, short match streaks or different rating pools with genuine playing-strength gains.

## 1. Freeze the baseline

Use the exact 1.0.0 release source revision:

`7bb1840abb25b29a1aab18b4e3ae7a0e9a583728`

Record the release executable SHA-256 separately for every platform build. Do not compare a locally rebuilt binary against the released one without identifying that difference.

For every run, save:

- Fotoday version, Git commit and executable SHA-256.
- Compiler name/version and exact build flags.
- Operating system, CPU model, memory and power/performance mode.
- UCI options, hash size, thread count and any network/book/tablebase files.
- Time control, opening suite/seed, opponent names and opponent versions.
- PGN, match-manager output, rating-calculator input/output and logs.

The 1,480 Elo observation is a hypothesis to reproduce, not yet a stable baseline rating. Its opponent pool, list, time control, hardware and game count must accompany it.

## 2. Correctness gates before matches

Run the repository's existing tests:

```sh
make clean
make
make test
```

Also require:

- Perft agreement on a recognized suite of positions, not only the starting position.
- Special-move coverage: castling, en passant, all promotions, pins and checks.
- Draw and mate precedence, repetition history, 50-move counter and insufficient material.
- UCI protocol checks for `uci`, `isready`, `ucinewgame`, `position`, `go`, `stop` and `bestmove`.
- Sanitizer runs in development builds where supported.

Never interpret a match result from a build with a known legality or protocol defect as a valid strength measurement.

### Incremental position-key correctness

The regression suite runs `tests/hash_consistency.py`, which sends several positions through the UCI interface and invokes Fotoday's diagnostic `hashcheck` command. The diagnostic compares the cached Zobrist key and FIDE repetition key against a full board recomputation for the current position and every legal child move.

The fixtures cover ordinary moves, en-passant capture, legal and pinned en-passant rights, white and black castling, promotion, and capture of a rook on its original square. The same diagnostic also rebuilds per-color occupancy masks, per-piece masks and king-square caches from the mailbox board and compares them with incrementally maintained values. Attack detection and attacker counts are checked against the original mailbox reference for every square and color. For each legal move in the fixture positions, the diagnostic makes the move in place, compares the resulting full position with the copy-based reference, unmakes it and verifies exact restoration of board, side, castling, en-passant square, counters, hash, occupancy, piece masks and king caches. The search benchmark JSON includes source revision, executable SHA-256, platform and CPU metadata. CI uploads the report as a workflow artifact. These checks validate state correctness and search behavior; they do not measure playing strength.

## 3. Fixed-position engine benchmarks

Maintain a versioned FEN suite covering opening, middlegame, tactical, quiet, defensive and endgame positions.

For each build, record at fixed node budgets:

- Nodes and elapsed time.
- Nodes per second.
- Completed depth and selective depth.
- Principal variation and score.
- Best move agreement with the parent build.
- Memory use and any timeout/crash.

Use the same position order and budgets for every build. A fixed-node test helps isolate search changes; a fixed-time test measures practical hardware performance. Keep both.

### Same-runner baseline comparison

CI builds the exact `v1.0.0` tag, the current candidate, and selected immediate-parent snapshots with the same compiler and machine; runs the same FEN set with a fixed node budget for three independent trials per position; compares median throughput; and archives raw JSON reports plus comparison reports. This helps isolate the engineering effect of individual changes such as compact undo and aspiration windows. It measures search throughput and records move/depth changes; it is not an Elo test. The v1.0.0 baseline source is pinned to commit `337262bcc3ce1e021dc87f56d331385a2a13f9dc`.

### Fixed-node benchmark command

After building the engine, run the same position suite with a fixed node budget per position:

```sh
make benchmark BENCH_NODES=100000
```

This prints a JSON report with the selected move, completed depth, selective depth, node count, elapsed time, score and principal variation for each benchmark position. The suite includes the initial position, a rook-and-pawn endgame and a king-and-pawn endgame. Higher-branching special-move and tactical positions remain in the perft correctness suite rather than the compact search benchmark. Its FEN fullmove counters are set beyond the Gambit Hunt window so the measurements focus on the shared search core rather than the separate queen-offer budget.

The regression target runs a smaller 5,000-node-per-position smoke benchmark to verify that the UCI benchmark harness still works:

```sh
make test
```

The benchmark intentionally launches a fresh engine process for each position so transposition-table contents do not leak between positions. Compare identical binaries, compilers, CPU conditions and node budgets. This is an engineering/performance diagnostic, **not an Elo estimate**.

## 4. Match protocol

The repository includes an optional, color-balanced UCI screening runner:

```sh
python -m pip install -r tests/requirements-match.txt
python tests/uci_match.py --engine-a ./fotoday --engine-b /path/to/reference-engine \
  --pairs 10 --movetime-ms 250 --hash-mb 128 --threads 1 \
  --out-dir results/fotoday-screen
```

It saves complete PGNs, a per-game CSV and JSON metadata with executable hashes, engine names, UCI options, hardware and W-D-L. Each opening is played twice with colors swapped. The runner is for screening and reproducibility; twenty games are not enough for a public rating claim. Its optional `chess` package is a separate test dependency and is not linked into or distributed with the MIT-licensed engine. See [MATCH_TESTING.md](MATCH_TESTING.md) for full commands and licensing notes.

For larger or more sophisticated events, use Cute Chess CLI or an equivalent UCI tournament manager.

- Play both colors against each opponent.
- Use the same opening set and balanced opening/color allocation for every candidate.
- Use the same time control, hash allocation, thread allocation and hardware.
- Run one candidate at a time per physical machine unless CPU allocation is controlled.
- Include multiple opponents spanning the candidate's expected strength range.
- Preserve all PGNs and engine logs.

A small match is only a smoke test. Use an initial screening batch to detect obvious regressions, then substantially larger samples and sequential testing for close decisions. Do not turn a small sample into a public Elo claim.

## 5. Statistical decisions

Use SPRT when the match framework supports it, with hypotheses and error rates chosen before the match begins. Otherwise report an Elo estimate with a confidence interval and the exact game count.

Report wins, draws and losses, not just the point score. Keep the rating pool and time control explicit: Elo values from different lists or controls are not interchangeable.

Do not claim 3,000+ Elo until a sufficiently large, independent test supports that result under a named rating system.

## 6. Result template

| Field | Value |
|---|---|
| Candidate revision / binary SHA-256 | |
| Parent revision / binary SHA-256 | |
| Compiler / flags | |
| CPU / OS | |
| Threads / hash | |
| Time control | |
| Opening suite / seed | |
| Opponents and rating source | |
| Games / W-D-L | |
| Score percentage | |
| Estimated Elo difference / interval | |
| SPRT hypotheses / result | |
| PGN and logs | |
| Correctness / tactical test result | |
| Notes | |

## 7. Tooling

Suggested tools:

- **Cute Chess CLI:** UCI match orchestration and PGN output.
- **Ordo:** rating estimates from match results.
- **SPRT-capable match runner:** sequential testing for strength changes.
- **Perft and tactical EPD suites:** move-generation and tactical correctness.
- **perf, Instruments or platform profiler:** CPU hotspot analysis.

Tool versions and complete commands should be saved with each benchmark report.
