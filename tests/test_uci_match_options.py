#!/usr/bin/env python3
"""Unit tests for the optional UCI match runner's option handling."""
from __future__ import annotations

import unittest

import chess.engine

from uci_match import configure_engine


class FakeEngine:
    def __init__(self) -> None:
        self.options = {
            "Hash": chess.engine.Option("Hash", "spin", 16, 1, 1024, None),
            "Threads": chess.engine.Option("Threads", "spin", 1, 1, 64, None),
            "UCI_LimitStrength": chess.engine.Option(
                "UCI_LimitStrength", "check", False, None, None, None
            ),
            "UCI_Elo": chess.engine.Option("UCI_Elo", "spin", 3000, 1320, 3190, None),
            "Skill Level": chess.engine.Option("Skill Level", "spin", 20, 0, 20, None),
        }
        self.applied: dict[str, object] = {}

    def configure(self, options: dict[str, object]) -> None:
        self.applied.update(options)


class MatchOptionTests(unittest.TestCase):
    def test_strength_limited_stockfish_options_are_typed(self) -> None:
        engine = FakeEngine()
        configured = configure_engine(
            engine,
            hash_mb=128,
            threads=1,
            custom_options=["UCI_LimitStrength=true", "UCI_Elo=1400"],
        )
        self.assertEqual(configured["Hash"], 128)
        self.assertEqual(configured["Threads"], 1)
        self.assertIs(configured["UCI_LimitStrength"], True)
        self.assertEqual(configured["UCI_Elo"], 1400)
        self.assertEqual(engine.applied, configured)

    def test_explicit_option_overrides_default_hash(self) -> None:
        engine = FakeEngine()
        configured = configure_engine(
            engine, hash_mb=128, threads=1, custom_options=["Hash=64"]
        )
        self.assertEqual(configured["Hash"], 64)

    def test_older_skill_level_option_is_supported(self) -> None:
        engine = FakeEngine()
        configured = configure_engine(
            engine, hash_mb=128, threads=1, custom_options=["Skill Level=5"]
        )
        self.assertEqual(configured["Skill Level"], 5)

    def test_false_boolean_is_parsed_correctly(self) -> None:
        engine = FakeEngine()
        configured = configure_engine(
            engine,
            hash_mb=128,
            threads=1,
            custom_options=["UCI_LimitStrength=false"],
        )
        self.assertIs(configured["UCI_LimitStrength"], False)

    def test_invalid_boolean_is_rejected(self) -> None:
        with self.assertRaisesRegex(ValueError, "Invalid boolean"):
            configure_engine(
                FakeEngine(),
                hash_mb=128,
                threads=1,
                custom_options=["UCI_LimitStrength=sometimes"],
            )

    def test_out_of_range_rating_is_rejected(self) -> None:
        with self.assertRaises(ValueError):
            configure_engine(
                FakeEngine(),
                hash_mb=128,
                threads=1,
                custom_options=["UCI_Elo=9999"],
            )

    def test_unknown_option_is_rejected(self) -> None:
        with self.assertRaisesRegex(ValueError, "does not advertise"):
            configure_engine(
                FakeEngine(),
                hash_mb=128,
                threads=1,
                custom_options=["NotARealOption=1"],
            )

    def test_malformed_option_is_rejected(self) -> None:
        with self.assertRaisesRegex(ValueError, "expected NAME=VALUE"):
            configure_engine(
                FakeEngine(),
                hash_mb=128,
                threads=1,
                custom_options=["UCI_Elo"],
            )


if __name__ == "__main__":
    unittest.main(verbosity=2)
