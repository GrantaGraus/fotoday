#!/usr/bin/env python3
"""Compare fixed-node engineering benchmark reports; this is not an Elo calculator."""
from __future__ import annotations

import argparse
import json
from pathlib import Path
from typing import Any


def load_report(path: Path) -> dict[str, Any]:
    report = json.loads(path.read_text(encoding="utf-8"))
    if not isinstance(report, dict) or "positions" not in report:
        raise ValueError(f"Invalid benchmark report: {path}")
    return report


def nps(result: dict[str, Any]) -> float:
    # Summary records already contain the aggregate NPS value; position rows
    # instead carry their own node count and wall-clock duration.
    if "aggregate_nps" in result:
        return float(result.get("aggregate_nps") or 0)
    if "median_nps" in result:
        return float(result.get("median_nps") or 0)
    nodes = float(result.get("nodes") or 0)
    elapsed = float(result.get("wall_time_ms") or 0)
    return nodes * 1000.0 / elapsed if elapsed > 0 else 0.0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("baseline", type=Path)
    parser.add_argument("candidate", type=Path)
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()

    baseline = load_report(args.baseline)
    candidate = load_report(args.candidate)
    baseline_positions = {item["position"]: item for item in baseline["positions"]}
    candidate_positions = {item["position"]: item for item in candidate["positions"]}
    if set(baseline_positions) != set(candidate_positions):
        raise ValueError("Baseline and candidate benchmark position sets differ")

    baseline_total = nps(baseline["summary"])
    candidate_total = nps(candidate["summary"])
    overall_delta = (
        (candidate_total / baseline_total - 1.0) * 100.0
        if baseline_total > 0 else None
    )

    rows = []
    for name in baseline_positions:
        old = baseline_positions[name]
        new = candidate_positions[name]
        old_nps = nps(old)
        new_nps = nps(new)
        rows.append({
            "position": name,
            "baseline_nps": round(old_nps, 2),
            "candidate_nps": round(new_nps, 2),
            "nps_change_percent": round((new_nps / old_nps - 1.0) * 100.0, 2)
                if old_nps > 0 else None,
            "baseline_depth": old.get("depth"),
            "candidate_depth": new.get("depth"),
            "baseline_bestmove": old.get("bestmove"),
            "candidate_bestmove": new.get("bestmove"),
        })

    result = {
        "baseline_source": baseline.get("git_commit"),
        "baseline_binary_sha256": baseline.get("binary_sha256"),
        "candidate_source": candidate.get("git_commit"),
        "candidate_binary_sha256": candidate.get("binary_sha256"),
        "node_budget_per_position": candidate.get("node_budget_per_position"),
        "environment": candidate.get("environment"),
        "baseline_aggregate_nps": round(baseline_total, 2),
        "candidate_aggregate_nps": round(candidate_total, 2),
        "aggregate_nps_change_percent": round(overall_delta, 2) if overall_delta is not None else None,
        "positions": rows,
        "note": "Same-runner fixed-node throughput comparison only. This is not an Elo or playing-strength result.",
    }

    rendered = json.dumps(result, indent=2)
    print(rendered)
    if args.output:
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(rendered + "\n", encoding="utf-8")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
