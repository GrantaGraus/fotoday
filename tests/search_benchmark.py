#!/usr/bin/env python3
"""Run reproducible fixed-node UCI search benchmarks (not an Elo test)."""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import platform
import queue
import statistics
import re
import subprocess
import threading
import time
from pathlib import Path
from typing import Any

MOVE_RE = re.compile(r"^(?:[a-h][1-8][a-h][1-8][qrbn]?|0000)$")


def parse_info(line: str) -> dict[str, Any] | None:
    tokens = line.split()
    if not tokens or tokens[0] != "info":
        return None

    result: dict[str, Any] = {"raw": line}
    i = 1
    while i < len(tokens):
        token = tokens[i]
        if token in {"depth", "seldepth", "nodes", "time", "multipv"} and i + 1 < len(tokens):
            try:
                result[token] = int(tokens[i + 1])
            except ValueError:
                pass
            i += 2
        elif token == "score" and i + 2 < len(tokens):
            result["score"] = f"{tokens[i + 1]} {tokens[i + 2]}"
            i += 3
        elif token == "pv":
            result["pv"] = tokens[i + 1:]
            break
        else:
            i += 1
    return result


def run_search(binary: str, label: str, position: str, node_budget: int,
               timeout_seconds: float) -> dict[str, Any]:
    process = subprocess.Popen(
        [binary],
        stdin=subprocess.PIPE,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        text=True,
        bufsize=1,
    )
    assert process.stdin is not None
    assert process.stdout is not None

    output_queue: queue.Queue[str | None] = queue.Queue()

    def reader() -> None:
        try:
            for output_line in process.stdout:
                output_queue.put(output_line.rstrip("\r\n"))
        finally:
            output_queue.put(None)

    threading.Thread(target=reader, daemon=True).start()

    def send(command: str) -> None:
        process.stdin.write(command + "\n")
        process.stdin.flush()

    def read_until(predicate, deadline: float, context: str) -> list[str]:
        collected: list[str] = []
        while time.monotonic() < deadline:
            remaining = max(0.01, deadline - time.monotonic())
            try:
                line = output_queue.get(timeout=remaining)
            except queue.Empty as exc:
                raise TimeoutError(f"Timed out while waiting for {context}") from exc
            if line is None:
                raise RuntimeError(f"Engine exited while waiting for {context}: {collected}")
            collected.append(line)
            if predicate(line):
                return collected
        raise TimeoutError(f"Timed out while waiting for {context}")

    try:
        send("uci")
        read_until(lambda line: line.strip() == "uciok",
                   time.monotonic() + timeout_seconds, "uciok")
        send("isready")
        read_until(lambda line: line.strip() == "readyok",
                   time.monotonic() + timeout_seconds, "readyok")

        if position == "startpos":
            send("position startpos")
        else:
            send("position fen " + position)

        start = time.monotonic()
        send(f"go nodes {node_budget}")
        lines = read_until(lambda line: line.startswith("bestmove "),
                           start + timeout_seconds, "bestmove")
        wall_ms = (time.monotonic() - start) * 1000.0

        bestmove_line = next(line for line in reversed(lines) if line.startswith("bestmove "))
        bestmove_parts = bestmove_line.split()
        if len(bestmove_parts) < 2 or not MOVE_RE.fullmatch(bestmove_parts[1]):
            raise RuntimeError(f"Malformed UCI bestmove: {bestmove_line}")

        infos = [parsed for line in lines if (parsed := parse_info(line)) is not None]
        final_info = max(infos, key=lambda item: item.get("depth", 0), default={})
        depth = int(final_info.get("depth", 0))
        if depth < 1:
            raise RuntimeError(f"No completed search iteration for {label}; output: {lines}")

        return {
            "position": label,
            "bestmove": bestmove_parts[1],
            "depth": depth,
            "seldepth": final_info.get("seldepth"),
            "nodes": final_info.get("nodes"),
            "engine_time_ms": final_info.get("time"),
            "wall_time_ms": round(wall_ms, 3),
            "score": final_info.get("score"),
            "pv": final_info.get("pv", []),
        }
    finally:
        try:
            send("quit")
            process.wait(timeout=2)
        except Exception:
            process.terminate()
            try:
                process.wait(timeout=2)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait()


def load_positions(path: Path) -> list[tuple[str, str]]:
    positions: list[tuple[str, str]] = []
    for line_number, raw in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        if "|" not in line:
            raise ValueError(f"{path}:{line_number}: expected POSITION|LABEL")
        position, label = (part.strip() for part in line.split("|", 1))
        if not position or not label:
            raise ValueError(f"{path}:{line_number}: empty position or label")
        positions.append((label, position))
    if not positions:
        raise ValueError(f"No benchmark positions found in {path}")
    return positions


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("engine", nargs="?", default="./fotoday",
                        help="Path to the Fotoday UCI executable")
    parser.add_argument("--nodes", type=int, default=100_000,
                        help="Fixed node budget per position (default: 100000)")
    parser.add_argument("--repeats", type=int, default=1,
                        help="Independent trials per position (default: 1)")
    parser.add_argument("--timeout", type=float, default=60.0,
                        help="Maximum seconds allowed for each position")
    parser.add_argument("--positions", type=Path,
                        default=Path(__file__).with_name("benchmark_positions.txt"))
    parser.add_argument("--output", type=Path,
                        help="Optional path to save the JSON report")
    args = parser.parse_args()

    if args.nodes < 1:
        parser.error("--nodes must be positive")
    if args.timeout <= 0:
        parser.error("--timeout must be positive")
    if args.repeats < 1:
        parser.error("--repeats must be positive")

    engine = str(Path(args.engine).resolve())
    if not Path(engine).is_file():
        parser.error(f"Engine executable not found: {engine}")

    results = []
    for label, position in load_positions(args.positions):
        trials = [
            run_search(engine, label, position, args.nodes, args.timeout)
            for _ in range(args.repeats)
        ]
        trial_nps = [
            float(trial.get("nodes") or 0) * 1000.0 / max(1.0, float(trial["wall_time_ms"]))
            for trial in trials
        ]
        move_counts: dict[str, int] = {}
        for trial in trials:
            move = str(trial["bestmove"])
            move_counts[move] = move_counts.get(move, 0) + 1
        majority_move = max(move_counts, key=move_counts.get)
        results.append({
            "position": label,
            "bestmove": majority_move,
            "depth": int(statistics.median(int(trial["depth"]) for trial in trials)),
            "seldepth": int(statistics.median(int(trial.get("seldepth") or 0) for trial in trials)),
            "nodes": int(statistics.median(int(trial.get("nodes") or 0) for trial in trials)),
            "engine_time_ms": round(statistics.median(float(trial.get("engine_time_ms") or 0) for trial in trials), 3),
            "wall_time_ms": round(statistics.median(float(trial["wall_time_ms"]) for trial in trials), 3),
            "median_nps": round(statistics.median(trial_nps), 2),
            "repeats": len(trials),
            "trials": trials,
        })
    total_nodes = sum(int(result.get("nodes") or 0) for result in results)
    total_wall_ms = sum(float(result["wall_time_ms"]) for result in results)
    try:
        git_commit = os.environ.get("FOTODAY_SOURCE_SHA") or subprocess.run(
            ["git", "rev-parse", "HEAD"], capture_output=True, text=True, check=True
        ).stdout.strip()
    except (OSError, subprocess.CalledProcessError):
        git_commit = os.environ.get("GITHUB_SHA")

    binary_sha256 = hashlib.sha256(Path(engine).read_bytes()).hexdigest()
    report = {
        "engine": engine,
        "git_commit": git_commit,
        "binary_sha256": binary_sha256,
        "environment": {
            "platform": platform.platform(),
            "machine": platform.machine(),
            "processor": platform.processor(),
            "logical_cpu_count": os.cpu_count(),
            "python": platform.python_version(),
        },
        "node_budget_per_position": args.nodes,
        "repeats_per_position": args.repeats,
        "positions": results,
        "summary": {
            "position_count": len(results),
            "reported_nodes": total_nodes,
            "wall_time_ms": round(total_wall_ms, 3),
            "aggregate_nps": round(total_nodes * 1000 / total_wall_ms) if total_wall_ms > 0 else None,
        },
        "note": "Fixed-node engineering benchmark only; not an Elo estimate.",
    }
    rendered = json.dumps(report, indent=2)
    print(rendered)
    if args.output:
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(rendered + "\n", encoding="utf-8")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
