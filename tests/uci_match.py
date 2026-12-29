#!/usr/bin/env python3
"""Run color-balanced matches between two UCI engines and preserve all results."""
from __future__ import annotations

import argparse
import csv
import datetime as dt
import hashlib
import json
import os
import platform
import random
import shlex
import shutil
import sys
from pathlib import Path
from typing import Any

try:
    import chess
    import chess.engine
    import chess.pgn
except ImportError as exc:
    raise SystemExit(
        "Missing optional match dependency. Install it with: "
        "python -m pip install -r tests/requirements-match.txt"
    ) from exc


OPENINGS: tuple[tuple[str, tuple[str, ...]], ...] = (
    ("Ruy Lopez", ("e2e4", "e7e5", "g1f3", "b8c6", "f1b5")),
    ("Italian Game", ("e2e4", "e7e5", "g1f3", "b8c6", "f1c4", "f8c5")),
    ("Queen's Gambit", ("d2d4", "d7d5", "c2c4", "e7e6", "b1c3", "g8f6")),
    ("Open Sicilian", ("e2e4", "c7c5", "g1f3", "d7d6", "d2d4", "c5d4", "f3d4", "g8f6")),
    ("French Defence", ("e2e4", "e7e6", "d2d4", "d7d5", "b1c3", "g8f6")),
    ("English Opening", ("c2c4", "e7e5", "b1c3", "g8f6", "g2g3")),
    ("Caro-Kann", ("e2e4", "c7c6", "d2d4", "d7d5", "b1c3", "d5e4", "c3e4")),
    ("King's Indian", ("d2d4", "g8f6", "c2c4", "g7g6", "b1c3", "f8g7", "e2e4", "d7d6")),
)


def executable_command(value: str) -> tuple[list[str], Path | None]:
    raw = value.strip()
    if not raw:
        raise ValueError("Engine command cannot be empty")

    # Most callers supply a single executable path. Check it before tokenizing
    # so Windows paths containing spaces survive shell/argument parsing.
    direct_path = Path(raw.strip("\\\"'")).expanduser()
    if direct_path.is_file():
        resolved = direct_path.resolve()
        return [str(resolved)], resolved

    command = shlex.split(value, posix=(os.name != "nt"))
    if os.name == "nt":
        # shlex in non-POSIX mode preserves quote characters; remove only
        # balanced outer quotes from arguments such as a path with spaces.
        command = [
            arg[1:-1] if len(arg) >= 2 and arg[0] == arg[-1] and arg[0] in "\\\"'" else arg
            for arg in command
        ]
    if not command:
        raise ValueError("Engine command cannot be empty")

    candidate = Path(command[0]).expanduser()
    resolved = candidate.resolve() if candidate.is_file() else None
    if resolved is None:
        located = shutil.which(command[0])
        if located:
            resolved = Path(located).resolve()
    if resolved is None:
        raise FileNotFoundError(f"Cannot find engine executable: {command[0]}")
    command[0] = str(resolved)
    return command, resolved


def sha256_file(path: Path | None) -> str | None:
    if path is None:
        return None
    digest = hashlib.sha256()
    with path.open("rb") as handle:
        for block in iter(lambda: handle.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def configure_engine(
    engine: chess.engine.SimpleEngine,
    hash_mb: int,
    threads: int,
    custom_options: list[str] | None = None,
) -> dict[str, Any]:
    requested: dict[str, Any] = {}
    available = engine.options
    if "Hash" in available:
        requested["Hash"] = hash_mb
    if "Threads" in available:
        requested["Threads"] = threads

    # Explicit per-engine options are parsed using the option schema advertised
    # by the UCI engine. Unknown names and invalid values fail loudly.
    for specification in custom_options or []:
        name, separator, raw_value = specification.partition("=")
        name = name.strip()
        raw_value = raw_value.strip()
        if not separator or not name:
            raise ValueError(
                f"Invalid UCI option {specification!r}; expected NAME=VALUE"
            )
        option = available.get(name)
        if option is None:
            raise ValueError(
                f"Engine does not advertise UCI option {name!r}; available: "
                + ", ".join(available.keys())
            )
        if option.is_managed():
            raise ValueError(f"UCI option {name!r} is managed by the match runner")

        if option.type == "check":
            lowered = raw_value.lower()
            if lowered not in {"true", "false", "1", "0", "yes", "no", "on", "off"}:
                raise ValueError(f"Invalid boolean value for UCI option {name!r}: {raw_value!r}")
            parsed_value: Any = lowered in {"true", "1", "yes", "on"}
        else:
            try:
                parsed_value = option.parse(raw_value)
            except Exception as exc:
                raise ValueError(
                    f"Invalid value for UCI option {name!r}: {raw_value!r}: {exc}"
                ) from exc
        requested[name] = parsed_value

    if requested:
        engine.configure(requested)
    return requested


def engine_label(engine: chess.engine.SimpleEngine, fallback: str) -> str:
    identity = getattr(engine, "id", {}) or {}
    return str(identity.get("name") or fallback)


def outcome_result(board: chess.Board) -> tuple[str, str] | None:
    outcome = board.outcome(claim_draw=True)
    if outcome is None:
        return None
    return outcome.result(), outcome.termination.name.replace("_", " ").lower()


def play_game(
    engine_a: chess.engine.SimpleEngine,
    engine_b: chess.engine.SimpleEngine,
    label_a: str,
    label_b: str,
    opening_name: str,
    opening_moves: tuple[str, ...],
    a_is_white: bool,
    game_number: int,
    args: argparse.Namespace,
) -> tuple[chess.pgn.Game, dict[str, Any], bool]:
    board = chess.Board()
    game = chess.pgn.Game()
    node: chess.pgn.GameNode = game
    for uci in opening_moves:
        move = chess.Move.from_uci(uci)
        if move not in board.legal_moves:
            raise ValueError(f"Opening {opening_name!r} contains illegal move {uci}")
        node = node.add_variation(move)
        board.push(move)

    game.headers["Event"] = "Fotoday controlled UCI match"
    game.headers["Site"] = "Local match runner"
    game.headers["Date"] = dt.datetime.now(dt.timezone.utc).strftime("%Y.%m.%d")
    game.headers["Round"] = str(game_number)
    game.headers["White"] = label_a if a_is_white else label_b
    game.headers["Black"] = label_b if a_is_white else label_a
    game.headers["Opening"] = opening_name
    game.headers["TimeControl"] = f"{args.movetime_ms} ms/move"
    game.headers["Termination"] = "unknown"

    engine_failed = False
    result_text = "1/2-1/2"
    termination = "maximum ply adjudication"

    while board.ply() < args.max_plies:
        terminal = outcome_result(board)
        if terminal:
            result_text, termination = terminal
            break

        moving_is_white = board.turn == chess.WHITE
        a_to_move = moving_is_white == a_is_white
        current_engine = engine_a if a_to_move else engine_b
        try:
            played = current_engine.play(
                board,
                chess.engine.Limit(time=args.movetime_ms / 1000.0),
                game=game,
                info=chess.engine.INFO_BASIC,
            )
        except Exception as exc:  # Record a protocol/timeout failure as a forfeit.
            result_text = "0-1" if moving_is_white else "1-0"
            termination = f"forfeit: {type(exc).__name__}: {exc}"
            engine_failed = True
            break

        if played.resigned:
            result_text = "0-1" if moving_is_white else "1-0"
            termination = "resignation"
            break
        if played.move is None or played.move not in board.legal_moves:
            result_text = "0-1" if moving_is_white else "1-0"
            termination = "forfeit: missing or illegal move"
            engine_failed = True
            break

        node = node.add_variation(played.move)
        board.push(played.move)
        terminal = outcome_result(board)
        if terminal:
            result_text, termination = terminal
            break

    game.headers["Result"] = result_text
    game.headers["Termination"] = termination
    game.headers["PlyCount"] = str(board.ply())

    if result_text == "1-0":
        a_score = 1.0 if a_is_white else 0.0
    elif result_text == "0-1":
        a_score = 0.0 if a_is_white else 1.0
    else:
        a_score = 0.5

    row = {
        "game": game_number,
        "opening": opening_name,
        "a_color": "white" if a_is_white else "black",
        "result": result_text,
        "a_score": a_score,
        "termination": termination,
        "plies": board.ply(),
        "white": game.headers["White"],
        "black": game.headers["Black"],
    }
    return game, row, engine_failed


def write_results(out_dir: Path, games: list[chess.pgn.Game], rows: list[dict[str, Any]],
                  metadata: dict[str, Any]) -> None:
    pgn_path = out_dir / "games.pgn"
    with pgn_path.open("w", encoding="utf-8", newline="\n") as handle:
        exporter = chess.pgn.StringExporter(headers=True, variations=False, comments=False)
        for game in games:
            handle.write(game.accept(exporter))
            handle.write("\n\n")

    csv_path = out_dir / "results.csv"
    fieldnames = ["game", "opening", "a_color", "result", "a_score",
                  "termination", "plies", "white", "black"]
    with csv_path.open("w", encoding="utf-8", newline="") as handle:
        writer = csv.DictWriter(handle, fieldnames=fieldnames)
        writer.writeheader()
        writer.writerows(rows)

    a_wins = sum(1 for row in rows if row["a_score"] == 1.0)
    draws = sum(1 for row in rows if row["a_score"] == 0.5)
    a_losses = sum(1 for row in rows if row["a_score"] == 0.0)
    metadata["results"] = {
        "games_completed": len(rows),
        "engine_a_wins": a_wins,
        "draws": draws,
        "engine_a_losses": a_losses,
        "engine_a_score_points": sum(row["a_score"] for row in rows),
        "engine_a_score_percent": round(
            100.0 * sum(row["a_score"] for row in rows) / len(rows), 2
        ) if rows else None,
    }
    (out_dir / "metadata.json").write_text(
        json.dumps(metadata, indent=2) + "\n", encoding="utf-8"
    )


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--engine-a", required=True, help="UCI command or executable path for engine A")
    parser.add_argument("--engine-b", required=True, help="UCI command or executable path for engine B")
    parser.add_argument("--label-a", default="Fotoday candidate", help="PGN label for engine A")
    parser.add_argument("--label-b", default="Reference engine", help="PGN label for engine B")
    parser.add_argument("--pairs", type=int, default=10,
                        help="Opening pairs; each pair plays once with each engine as White (default: 10)")
    parser.add_argument("--movetime-ms", type=int, default=250, help="Fixed time per move in milliseconds")
    parser.add_argument("--hash-mb", type=int, default=128, help="Hash option when supported by both engines")
    parser.add_argument("--threads", type=int, default=1, help="Threads option when supported by each engine")
    parser.add_argument(
        "--engine-a-option", action="append", default=[], metavar="NAME=VALUE",
        help="Additional UCI option for engine A (repeatable)",
    )
    parser.add_argument(
        "--engine-b-option", action="append", default=[], metavar="NAME=VALUE",
        help="Additional UCI option for engine B (repeatable)",
    )
    parser.add_argument("--max-plies", type=int, default=300, help="Maximum total plies before a draw adjudication")
    parser.add_argument("--engine-timeout", type=float, default=60.0, help="Protocol timeout in seconds")
    parser.add_argument("--seed", type=int, default=20261229, help="Opening-order random seed")
    parser.add_argument("--out-dir", type=Path, default=None, help="Output directory (default: timestamped match-results folder)")
    args = parser.parse_args()

    if args.pairs < 1 or args.movetime_ms < 1 or args.hash_mb < 1 or args.threads < 1:
        parser.error("--pairs, --movetime-ms, --hash-mb and --threads must be positive")
    if args.max_plies < 8 or args.engine_timeout <= 0:
        parser.error("--max-plies must be at least 8 and --engine-timeout must be positive")

    command_a, path_a = executable_command(args.engine_a)
    command_b, path_b = executable_command(args.engine_b)
    out_dir = args.out_dir or (
        Path("match-results") / dt.datetime.now().strftime("%Y%m%d-%H%M%S")
    )
    out_dir = out_dir.expanduser().resolve()
    if out_dir.exists() and any(out_dir.iterdir()):
        parser.error(f"Output directory already exists and is not empty: {out_dir}")
    out_dir.mkdir(parents=True, exist_ok=True)

    engine_a = engine_b = None
    completed_games: list[chess.pgn.Game] = []
    rows: list[dict[str, Any]] = []
    try:
        engine_a = chess.engine.SimpleEngine.popen_uci(command_a, timeout=args.engine_timeout)
        engine_b = chess.engine.SimpleEngine.popen_uci(command_b, timeout=args.engine_timeout)
        options_a = configure_engine(engine_a, args.hash_mb, args.threads, args.engine_a_option)
        options_b = configure_engine(engine_b, args.hash_mb, args.threads, args.engine_b_option)
        actual_a = engine_label(engine_a, args.label_a)
        actual_b = engine_label(engine_b, args.label_b)

        metadata: dict[str, Any] = {
            "created_utc": dt.datetime.now(dt.timezone.utc).isoformat(),
            "engine_a": {
                "label": args.label_a, "uci_name": actual_a, "command": command_a,
                "executable_sha256": sha256_file(path_a), "options_applied": options_a,
            },
            "engine_b": {
                "label": args.label_b, "uci_name": actual_b, "command": command_b,
                "executable_sha256": sha256_file(path_b), "options_applied": options_b,
            },
            "configuration": {
                "pairs": args.pairs, "movetime_ms": args.movetime_ms,
                "hash_mb": args.hash_mb, "threads": args.threads,
                "max_plies": args.max_plies, "seed": args.seed,
            },
            "environment": {
                "platform": platform.platform(), "processor": platform.processor(),
                "logical_cpu_count": os.cpu_count(), "python": sys.version,
            },
            "opening_suite": [name for name, _ in OPENINGS],
            "notes": "Color-balanced fixed-movetime screening result; not an official Elo rating.",
        }

        order = list(range(args.pairs))
        random.Random(args.seed).shuffle(order)
        game_number = 0
        stop_match = False
        for pair_index in order:
            opening_name, opening_moves = OPENINGS[pair_index % len(OPENINGS)]
            for a_is_white in (True, False):
                game_number += 1
                game, row, engine_failed = play_game(
                    engine_a, engine_b, actual_a, actual_b, opening_name,
                    opening_moves, a_is_white, game_number, args,
                )
                completed_games.append(game)
                rows.append(row)
                score = sum(item["a_score"] for item in rows)
                print(
                    f"Game {game_number:03d}: {opening_name}; A {row['a_color']}; "
                    f"{row['result']} ({row['termination']}); "
                    f"score {score:.1f}/{len(rows)}",
                    flush=True,
                )
                write_results(out_dir, completed_games, rows, metadata)
                if engine_failed:
                    stop_match = True
                    break
            if stop_match:
                break

        write_results(out_dir, completed_games, rows, metadata)
        summary = metadata["results"]
        print(
            f"\nCompleted {summary['games_completed']} games. "
            f"A score: {summary['engine_a_wins']}-{summary['draws']}-"
            f"{summary['engine_a_losses']} "
            f"({summary['engine_a_score_percent']}%).",
            flush=True,
        )
        print(f"Results saved to: {out_dir}")
        return 0 if not stop_match else 2
    finally:
        for engine in (engine_a, engine_b):
            if engine is not None:
                try:
                    engine.quit()
                except Exception:
                    pass


if __name__ == "__main__":
    raise SystemExit(main())
