# Fotoday — The Royal Gambiteer

> **Using a Windows laptop without enough RAM for Docker Desktop?** Follow [CODESPACES.md](CODESPACES.md) to build and upload Fotoday in GitHub Codespaces. Docker runs in the cloud; your laptop only needs a browser.

Fotoday is an experimental chess engine written in C++17. It is designed around a deliberately unusual, two-branch strategy:

1. **Gambit Hunt (up to the first 20 of Fotoday's moves):** look for a queen move that offers the queen to a legal capture. A candidate is accepted only when a short tactical search after the opponent takes the queen rates the resulting position above a configurable threshold.
2. **Royal Attack:** if the opponent accepts an identified queen offer, this mode stays active for the rest of the game. Its evaluation rewards pressure on enemy pieces, active pieces, and attacks around the enemy king.
3. **Royal Fortress:** if the opponent declines an identified queen offer, or no qualifying offer is found by the move limit, this mode stays active for the rest of the game. Its evaluation rewards defended pieces, penalizes hanging pieces, and values king shelter.

This is **version 0.1: a playable prototype, not a strong or fully validated tournament engine**. It includes its own legal move generator, FEN/UCI handling, iterative-deepening alpha-beta search, quiescence search, basic move ordering, a small transposition table, and the Fotoday mode controller. Search and evaluation are intentionally simple and will need tuning using games and tests.

## Build locally

Requirements: a C++17 compiler and pthreads.

```bash
make
```

Run the UCI engine:

```bash
./fotoday
```

Try these commands:

```text
uci
isready
position startpos
go depth 4
quit
```

Run the built-in move-generation checks:

```text
position startpos
perft 1
perft 2
perft 3
```

Expected starting-position node totals are 20, 400, and 8902.

Run the smoke test:

```bash
make test
```

## Build the Docker image

```bash
docker build -t fotoday:0.1 .
```

Check the container speaks UCI:

```bash
printf 'uci\nisready\nposition startpos\ngo depth 3\nquit\n' | docker run --rm -i fotoday:0.1
```

The MachinePlay upload flow builds the Dockerfile in the current directory. Its current engine tutorial says Python 3.12+ and a running Docker daemon are required for the CLI upload, and that `machineplay upload` checks the image speaks UCI before asking for an engine name and version. The documented sequence is:

```bash
uv tool install machineplay
machineplay login
# Complete the browser token step, then return to this folder:
machineplay upload
```

Use the stable engine name `Fotoday` and give each code change a new version label (for example `prototype-0.1`, `prototype-0.2`). MachinePlay's documentation is marked early-alpha/draft, so confirm its current UI and CLI before relying on exact workflow details.

## Engine options

Fotoday reports these UCI options:

- `GambitMaxMove` (default 20): maximum number of Fotoday moves to search for a queen offer.
- `GambitMinScore` (default -750): minimum post-acceptance search score in centipawns for a queen offer to qualify. Higher values are more conservative; lower values allow riskier sacrifices.
- `GambitOpportunityCost` (default 450): maximum centipawn gap between the normal best move and the evaluated queen offer. This prevents Fotoday from sacrificing when a much stronger ordinary move is available.
- `SacrificeSearchDepth` (default 3): tactical search depth after the opponent accepts the offered queen.

Example UCI commands:

```text
setoption name GambitMaxMove value 20
setoption name GambitMinScore value -750
setoption name GambitOpportunityCost value 450
setoption name SacrificeSearchDepth value 3
```

## Current design notes and limitations

- A queen offer is detected when Fotoday moves its queen to a square where the opponent has a legal capture. A decline is registered on the opponent's next move; acceptance is registered when that move captures the queen.
- Mode is reconstructed from the UCI move history, so it does not depend on a hidden server-side game session.
- The engine uses the first `go` side-to-move as its own color. That is appropriate for a normal UCI engine process assigned to one side of a game.
- The move generator and search need broader validation before serious tournament use. The test suite includes several standard perft positions covering castling, en passant, promotions, pins, and checks, plus a constructed queen-offer test for both opponent responses. These are still a limited sample of all legal-position edge cases.
- Threefold repetition and complete draw-claim logic are not implemented in search. The GUI/arbiter can still adjudicate game outcomes.
- The first implementation uses a simple handcrafted evaluation, not neural-network evaluation or tablebases.
- MachinePlay is documented as an early-alpha service. Its public runner documentation is also marked draft. Check current service status and documentation before uploading or running a public runner.

## Roadmap

1. Validate move generation against standard perft positions, including castling, en passant, promotions, and checks.
2. Add stronger search (transposition-table improvements, killer/history ordering, aspiration windows, better time management).
3. Improve attack and fortress evaluation from annotated games.
4. Run engine-vs-engine matches and tune gambit thresholds from measured results.
5. Tag every tested build as a separate MachinePlay version so results remain comparable.
