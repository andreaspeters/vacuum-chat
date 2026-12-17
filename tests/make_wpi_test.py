#!/usr/bin/env python3
"""Regression tests for the dependency-free WarpIN archive writer."""

from __future__ import annotations

import sys
import tempfile
import unittest
from pathlib import Path

SOURCE_ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(SOURCE_ROOT / "src" / "packages"))

import make_wpi  # noqa: E402


class MakeWpiTest(unittest.TestCase):
    def test_creates_readable_archive_with_staged_files(self) -> None:
        with tempfile.TemporaryDirectory() as temporary_directory:
            base = Path(temporary_directory)
            root = base / "stage"
            (root / "plugins").mkdir(parents=True)
            (root / "sdk").mkdir()
            (root / "vacuum.exe").write_bytes(b"MZ" + bytes(range(64)))
            (root / "plugins" / "matrix.dll").write_bytes(b"OMF" * 512)
            (root / "sdk" / "plugin.h").write_text("#pragma once\n", encoding="utf-8")
            script = base / "vacuum.wis"
            script.write_text("<WARPIN><HEAD></HEAD></WARPIN>\n", encoding="utf-8")
            output = base / "vacuum.wpi"

            count, _total, _orig, _comp = make_wpi.write_wpi(
                str(output), str(root), str(script), "2.2.0", "Vacuum Chat",
                ["sdk"]
            )

            self.assertEqual(count, 2)
            self.assertEqual(output.read_bytes()[:4], make_wpi.ARC_MAGIC)
            self.assertNotIn(b"sdk\\", output.read_bytes())
            # verify_wpi re-reads the format using WarpIN's header layout.
            make_wpi.verify_wpi(str(output), count, "WARPIN")

    def test_rejects_an_empty_staging_tree(self) -> None:
        with tempfile.TemporaryDirectory() as temporary_directory:
            base = Path(temporary_directory)
            root = base / "empty"
            root.mkdir()
            script = base / "vacuum.wis"
            script.write_text("<WARPIN>\n", encoding="utf-8")

            with self.assertRaises(RuntimeError):
                make_wpi.write_wpi(str(base / "vacuum.wpi"), str(root), str(script), "2.2.0", "Vacuum Chat")


if __name__ == "__main__":
    unittest.main()
