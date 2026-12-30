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

    def test_a_need_for_one_step_of_a_plan_waits_for_that_step_only(self):
        work = list_open_work.OpenWork(ROOT)
        work._ids["AB-M01"] = {"M01.1a", "M01.1b", "M01.1c"}
        for step in ("AB-M01", "AB-M01 M01.1b", "AB-M01 M01.1c"):
            work.items[step] = list_open_work.Item(step, "", "", "", "", "", "AB-M01")
        work.plans["AB-M01"] = next(iter(work.plans.values()))
        for needs, blockers in {
            "AB-M01.1a": set(),
            "AB-M01.1b": {"AB-M01 M01.1b"},
            "AB-M01.1a\u2013c": {"AB-M01 M01.1b", "AB-M01 M01.1c"},
            "AB-M01": {"AB-M01", "AB-M01 M01.1b", "AB-M01 M01.1c"},
        }.items():
            with self.subTest(needs):
                item = list_open_work.Item("X", "", "", needs, "", "", "X")
                work._resolve(item)
                self.assertEqual(blockers, item.blockers)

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
