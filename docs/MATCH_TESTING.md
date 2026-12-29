# Controlled engine matches

Use this optional tool to compare two UCI engines under a repeatable opening, color and hardware configuration. It writes complete PGNs, a per-game CSV, and JSON metadata containing engine identifiers, executable SHA-256 hashes, options, time control and machine details.

## Install the optional runner

Python 3.11 or newer is required.

\`\`\`sh
python -m pip install -r tests/requirements-match.txt
\`\`\`

The runner uses the separately installed \`chess\` 2.1.0 package for board legality, game adjudication, PGN output and UCI process orchestration. That package is GPL-3.0-or-later and is **not** linked into, vendored in, or shipped with Fotoday's MIT-licensed C++ executable. The optional helper does not change the engine's license.

## Initial 20-game screen

Build the engine you want to test and make sure the reference engine is available as a UCI executable. Then run:

\`\`\`sh
python tests/uci_match.py \\
  --engine-a ./fotoday \\
  --engine-b stockfish \\
  --label-a "Fotoday 2.0.0-dev" \\
  --label-b "Stockfish reference" \\
  --pairs 10 \\
  --movetime-ms 250 \\
  --hash-mb 128 \\
  --threads 1 \\
  --out-dir results/fotoday-vs-stockfish
\`\`\`

On Windows, pass the full path to the Stockfish executable, for example:

\`\`\`powershell
py tests/uci_match.py --engine-a .\\fotoday.exe --engine-b "C:\\Engines\\stockfish\\stockfish.exe" --label-a "Fotoday 2.0.0-dev" --label-b "Stockfish reference" --pairs 10 --movetime-ms 250 --hash-mb 128 --threads 1 --out-dir results\\fotoday-vs-stockfish
\`\`\`

Each opening pair is played twice, swapping the engines' colors. The default 10 pairs therefore produce 20 games. Both engines receive the same fixed time per move. The runner applies Hash and Threads only when the engine advertises those UCI options. Additional engine-specific UCI options can be supplied with repeatable `--engine-a-option NAME=VALUE` and `--engine-b-option NAME=VALUE` arguments; values are validated against each engine's advertised option schema and unsupported settings fail before the match. Games stop on a terminal chess result or are drawn at the configured maximum ply count.

### Testing against a strength-limited Stockfish

For Stockfish builds that advertise the `UCI_LimitStrength` and `UCI_Elo` options, you can ask it to use its built-in strength limiter:

```sh
python tests/uci_match.py \
  --engine-a ./fotoday \
  --engine-b /path/to/stockfish \
  --label-a "Fotoday 2.0.0-dev" \
  --label-b "Stockfish UCI_Elo 1400" \
  --pairs 10 --movetime-ms 250 --hash-mb 128 --threads 1 \
  --engine-b-option UCI_LimitStrength=true \
  --engine-b-option UCI_Elo=1400 \
  --out-dir results/fotoday-vs-stockfish-1400
```

The Stockfish build itself must advertise these exact option names and accept the requested rating value; otherwise, the runner stops and reports the supported options/range. Older builds may expose `Skill Level` instead, which can be set as `--engine-b-option "Skill Level=5"`. Stockfish's `UCI_Elo` is an internal strength-limiting control (and takes effect only with `UCI_LimitStrength=true`); it is not a direct conversion to a human, platform or FIDE rating. Different Stockfish versions and settings can therefore produce different playing strengths. For comparability, save the exact Stockfish version and executable hash recorded in `metadata.json`.

## Compare against the 1.0.0 release

Build the exact release tag separately so the baseline remains reproducible:

\`\`\`sh
git worktree add ../fotoday-v1.0.0 v1.0.0
make -C ../fotoday-v1.0.0 clean
make -C ../fotoday-v1.0.0 -j2
python tests/uci_match.py \\
  --engine-a ./fotoday \\
  --engine-b ../fotoday-v1.0.0/fotoday \\
  --label-a "Fotoday 2.0.0-dev" \\
  --label-b "Fotoday 1.0.0" \\
  --pairs 10 --movetime-ms 250 --hash-mb 128 --threads 1 \\
  --out-dir results/fotoday-2-vs-1
\`\`\`

Repeat the run against the same Stockfish binary, time control and machine after any meaningful strength change. Use a different output directory for every run; the runner refuses to overwrite non-empty output directories.

## Output and interpretation

- \`games.pgn\`: every game including opening moves and termination.
- \`results.csv\`: one row per game with engine A color, result, termination and score.
- \`metadata.json\`: engine names and binary hashes, configuration, platform, CPU count, opening suite, W-D-L and score percentage.

The match runner is a screening tool, not a rating calculator. Twenty games can reveal serious regressions but cannot establish a narrow Elo interval. For public rating claims, use a larger color-balanced match against a calibrated opponent pool and report the time control, machine, versions, game count and statistical uncertainty. Do not equate a Stockfish engine's internal skill setting with an official rating unless that setting has a documented calibration.
