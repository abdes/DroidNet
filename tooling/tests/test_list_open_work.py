"""Verify that the open work of this repository is listed, also when a file fails."""

import importlib.util
import subprocess
import sys
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[2]
SCRIPT = ROOT / "tooling/skills/what-next/list_open_work.py"

spec = importlib.util.spec_from_file_location("list_open_work", SCRIPT)
assert spec
assert spec.loader
list_open_work = importlib.util.module_from_spec(spec)
sys.modules[spec.name] = list_open_work
spec.loader.exec_module(list_open_work)


class ListOpenWork(unittest.TestCase):
    def test_every_file_of_this_repository_is_read(self):
        work = list_open_work.OpenWork(ROOT)
        self.assertEqual([], work.unreadable)
        self.assertTrue(work.roadmaps)

    def test_one_broken_plan_is_named_and_the_others_are_still_read(self):
        whole = list_open_work.OpenWork(ROOT)
        broken = next(iter(whole.plans.values())).path
        read_text = Path.read_text

        def fail_on_one(path: Path, encoding: str) -> str:
            if path == ROOT / broken:
                raise ValueError("first line\nsecond line")
            return read_text(path, encoding=encoding)

        with mock.patch.object(Path, "read_text", fail_on_one):
            work = list_open_work.OpenWork(ROOT)
        self.assertEqual(1, len(work.unreadable))
        self.assertIn(broken, work.unreadable[0])
        self.assertIn("ValueError: first line second line", work.unreadable[0])
        self.assertEqual(len(whole.plans) - 1, len(work.plans))

    def test_a_failure_of_the_script_is_one_line(self):
        result = subprocess.run(
            [sys.executable, str(SCRIPT)],
            capture_output=True,
            text=True,
            encoding="utf-8",
            check=False,
            cwd=ROOT,
            env={"PATH": "", "SYSTEMROOT": "C:/Windows"},
        )
        self.assertEqual(1, result.returncode)
        self.assertTrue(result.stderr.startswith("FAILED"), result.stderr)
        self.assertEqual(1, len(result.stderr.strip().splitlines()))


if __name__ == "__main__":
    unittest.main()
