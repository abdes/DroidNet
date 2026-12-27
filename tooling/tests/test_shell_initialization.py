"""Verify command discovery in the shell that invoked repository setup."""

import os
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SKIP_INSTALLS = "-NoRestore -NoToolRestore -NoPythonRestore -NoPreCommitHooks"


@unittest.skipUnless(os.name == "nt", "Windows shell activation")
class ShellInitialization(unittest.TestCase):
    def test_powershell_commands_survive_script_return_and_prompt(self):
        script = (
            f"& '{ROOT / 'init.ps1'}' {SKIP_INSTALLS} -NoSkills; "
            "$null = prompt; "
            "if (!(Get-Command traverse -ErrorAction Stop)) { exit 1 }; "
            "get-artifacts --help; traverse --help"
        )
        result = subprocess.run(
            ["powershell.exe", "-NoProfile", "-Command", script],
            capture_output=True,
            text=True,
            check=True,
        )
        self.assertIn("Ready in this PowerShell session", result.stdout)
        self.assertIn("usage: traverse", result.stdout)
        self.assertIn("usage: get-artifacts", result.stdout)

    def test_cmd_keeps_commands_available_in_the_calling_cmd(self):
        command = (
            f'call "{ROOT / "init.cmd"}" {SKIP_INSTALLS} -NoSkills'
            " && traverse --help && get-artifacts --help"
        )
        result = subprocess.run(
            ["cmd.exe", "/d", "/q"],
            input="@echo off\r\n" + command + "\r\nexit %errorlevel%\r\n",
            capture_output=True,
            text=True,
            check=True,
        )
        self.assertIn("Ready in this CMD session", result.stdout)
        self.assertIn("usage: traverse", result.stdout)

    def test_cmd_from_powershell_does_not_claim_parent_activation(self):
        script = f"& '{ROOT / 'init.cmd'}' {SKIP_INSTALLS} -NoSkills"
        result = subprocess.run(
            ["powershell.exe", "-NoProfile", "-Command", script],
            capture_output=True,
            text=True,
            check=True,
        )
        self.assertIn("To enable commands in PowerShell", result.stdout)
        self.assertNotIn("Ready in this", result.stdout)


@unittest.skipUnless(os.name == "nt", "Windows setup script")
class SkillCopy(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.claude = Path(folder.name) / "claude"
        self.names = [p.name for p in (ROOT / "tooling/skills").iterdir() if p.is_dir()]

    def initialize(self, *switches: str) -> str:
        script = f"& '{ROOT / 'init.ps1'}' {SKIP_INSTALLS} {' '.join(switches)}"
        result = subprocess.run(
            ["powershell.exe", "-NoProfile", "-Command", script],
            capture_output=True,
            text=True,
            check=True,
            env={**os.environ, "CLAUDE_CONFIG_DIR": str(self.claude)},
        )
        return result.stdout + result.stderr

    def copied(self, name: str) -> Path:
        return self.claude / "skills" / name / "SKILL.md"

    def test_every_skill_is_copied_and_a_changed_copy_is_renewed(self):
        self.claude.mkdir()
        self.assertTrue(self.names)
        self.initialize()
        for name in self.names:
            self.copied(name).write_text("old", encoding="utf-8")
        self.initialize()
        for name in self.names:
            source = ROOT / "tooling/skills" / name / "SKILL.md"
            self.assertEqual(source.read_bytes(), self.copied(name).read_bytes())

    def test_a_skill_from_elsewhere_is_left_alone(self):
        name = self.names[0]
        self.copied(name).parent.mkdir(parents=True)
        self.copied(name).write_text("mine", encoding="utf-8")
        self.assertIn("was not copied", self.initialize())
        self.assertEqual("mine", self.copied(name).read_text(encoding="utf-8"))

    def test_nothing_is_copied_without_a_claude_folder_or_when_skipped(self):
        self.initialize()
        self.assertFalse(self.claude.exists())
        self.claude.mkdir()
        self.initialize("-NoSkills")
        self.assertFalse((self.claude / "skills").exists())


if __name__ == "__main__":
    unittest.main()
