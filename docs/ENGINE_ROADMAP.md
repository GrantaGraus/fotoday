# Fotoday 2.0.0 — Engineering Roadmap

## Mission

Develop Fotoday into a competitive, independently implemented UCI chess engine while preserving the project's MIT license and its identity as **The Royal Gambiteer**.

A 3,000+ Elo result is a long-term research and engineering target, not a promised outcome. Any strength statement must name the rating pool, time control, hardware, engine build, opponent set, and statistical uncertainty.

## Current development status (2026-12-29)

The development branch currently contains these implemented foundations:

- Root and interior Principal Variation Search (PVS), plus iterative-deepening aspiration windows with widening re-search on fail-low/high.
- A fixed-node UCI search benchmark and representative position suite, with three-trial medians for CI before/after comparisons.
- CI comparison of the pinned `v1.0.0` source tag and the development candidate on the same runner, with JSON reports archived as workflow artifacts.
- Expanded perft correctness positions, retained separately from the search benchmark.
- Compact 8-bit piece storage in the 64-square board, with a compile-time position-size guard.
- Incrementally maintained Zobrist keys for ordinary moves, captures, en passant, castling, rook-right changes and promotions.
- Per-color occupancy bitboards, per-piece type bitboards (pawns through kings), and cached king squares, incrementally updated for ordinary moves, captures, en passant, castling and promotions.
- Bitboard-backed pawn, knight, king and sliding-piece attack detection/attacker enumeration; the original mailbox routines remain as a differential reference.
- Move generation iterates occupied squares rather than scanning the full board.
- Reversible make/unmake with compact undo records, now used by legal move filtering, perft and recursive search instead of copying full positions at every child.
- A diagnostic `hashcheck` command that compares incremental position/repetition keys, occupancy, every per-piece mask, king caches, attack answers and attacker counts against independent recomputation/reference routines, and verifies every legal move fully restores its parent position.
- CI coverage for build, regression, perft, benchmark smoke and hash consistency.

These are implementation milestones, not claims of a playing-strength gain. NNUE evaluation, further sliding-attack optimization and controlled engine matches remain outstanding.

## Non-negotiable project constraints

1. Keep Fotoday's own implementation and preserve the MIT license. Do not copy GPL-licensed engine code into the project.
2. Preserve UCI compatibility and legal-move correctness throughout the rewrite.
3. Keep the strategic personality separate from the objective chess core. Gambit Hunt, Royal Attack, and Royal Fortress may influence candidate selection only through explicitly tested, search-backed policies.
4. Every strength-related change must be benchmarked against a reproducible parent build.
5. Keep the existing 1.0.0 release available as a known comparison point. Do not rewrite or force-push release history.

## Target architecture

The current single translation unit should be split into components with narrow interfaces:

- `core/`: position, attacks, move generation, make/unmake, Zobrist keys, repetition and draw rules.
- `search/`: iterative deepening, alpha-beta/PVS, transposition table, move picker, time management and search heuristics.
- `eval/`: evaluation interface, handcrafted fallback and NNUE inference.
- `strategy/`: optional Fotoday personality, opening gambit policy and phase transitions.
- `uci/`: protocol, options, diagnostics and engine lifecycle.
- `tests/` and `tools/`: correctness suites, tactical suites, benchmarks and match automation.

The exact directory names may change during implementation; the separation of responsibilities should not.

## Milestones

### M0 — Baseline and measurement

- Pin the exact 1.0.0 source commit and release executable hashes.
- Record compiler, build flags, CPU, operating system, hash size, time control and engine options.
- Run the existing regression suite and perft suite.
- Establish nodes/second and fixed-position search benchmarks.
- Run balanced games against a set of reference engines and preserve PGNs and rating-calculator inputs.
- Treat the reported 1,480 Elo as preliminary until its games, opponents, time control and rating method are known.

**Exit gate:** a repeatable baseline report exists, and the current code passes its existing correctness tests.

### M1 — Correctness and observability

- Expand perft and edge-case coverage before changing move generation.
- Add test positions for pins, discovered checks, castling, en passant, promotions, repetition and mate/draw precedence.
- Add deterministic search benchmarks, node counts, nodes/second, principal variation output and reproducible engine configuration.
- Establish profiling before optimizing hotspots.

**Exit gate:** correctness tests detect deliberate move-generation faults, and benchmark runs are repeatable.

### M2 — High-performance board core

- Move toward bitboards, piece lists and precomputed attack masks.
- Replace full-position copies in the search path with reversible make/unmake and compact undo state.
- Maintain Zobrist keys incrementally, including castling and en-passant state.
- Use fixed-capacity or stack-backed move lists in hot paths.
- Keep a slow reference path or differential tests during the transition.

**Exit gate:** perft and differential tests agree with the reference implementation; fixed-workload throughput improves without correctness regressions.

### M3 — Modern search

Introduce and measure, one at a time:

- Further modern-search improvements beyond the implemented PVS and aspiration windows: transposition-table tuning, staged move ordering, SEE, killers/countermoves/history refinements, quiescence improvements, carefully tested reductions/pruning and time management.
- Strong transposition-table probing, replacement and mate-score normalization.
- Staged move ordering, including SEE-based capture ordering, killers, countermoves and history variants.
- Better quiescence search, including check evasions and selective capture handling.
- Carefully tuned late-move reductions, null-move pruning and futility/late-move pruning.
- Improved time management and search stability.

Selective pruning must be guarded against zugzwang, checks, tactical positions and other known failure cases.

**Exit gate:** tactical and match testing show a statistically supported improvement over the previous search version.

### M4 — Independent NNUE evaluation

- Define an evaluation interface so search is not coupled to a particular evaluator.
- Implement NNUE inference independently; do not transplant GPL engine implementation code.
- Select or train network weights only after checking their license and provenance.
- Validate feature updates against full recomputation.
- Benchmark inference speed, evaluation quality and playing strength.
- Retain a simple fallback evaluator for diagnostics and portability.

**Exit gate:** incremental and full NNUE evaluation agree, network provenance is documented, and matches demonstrate improvement.

### M5 — Tournament engineering

- Add parallel search only after single-threaded search is stable and measurable.
- Add optional Syzygy tablebase support with clear installation and licensing documentation.
- Improve opening diversity, time management and tournament reliability.
- Test release binaries across supported CPU targets and operating systems.

**Exit gate:** stable long matches, clean protocol behavior, and reproducible results across supported builds.

### M6 — Elite-strength research

- Automate self-play data generation and network/parameter experiments.
- Use controlled ablations to determine which features actually improve strength.
- Track rating with sequential testing and confidence intervals.
- Submit builds for independent testing only when the evidence and packaging are ready.

**Exit gate:** independently reproducible results on a named rating pool. No fixed Elo is guaranteed by completing a milestone.

## Personality and competitive modes

The chess core must be able to play without personality-specific bonuses. The intended interface is:

- **Classical:** objective engine play, without deliberate queen-offer preferences.
- **Royal Gambiteer:** the Fotoday identity, with Gambit Hunt, Royal Attack and Royal Fortress handled by a search-backed strategy layer.

A deliberate queen offer must be evaluated against the opponent's strongest legal responses, not just the first available capture. Personality mode must never silently corrupt the evaluation scale or transposition-table identity.

## Change protocol

For each strength-affecting change:

1. Preserve the parent binary and source revision.
2. Run build, regression, perft and tactical checks.
3. Record fixed-position search metrics.
4. Run balanced matches against the same reference set and time control.
5. Use SPRT or another declared statistical method for accept/reject decisions.
6. Publish the exact build, configuration, PGNs and analysis summary.

A faster engine is not necessarily a stronger engine, a deeper reported depth is not necessarily a better move, and a short match is not a defensible rating.
