# pyright: strict
"""The Python environment of a checkout repairs itself, with the real uv."""

import importlib.util
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from typing import Protocol, cast

SCRIPT = Path(__file__).resolve().parents[3] / "cmake/PrepareBuildPython.py"

# Builds the member without setuptools, so that nothing is downloaded.
BACKEND = """
import pathlib, zipfile

def build_editable(folder, config_settings=None, metadata_directory=None):
    name = "tool-1.0-py3-none-any.whl"
    info = "tool-1.0.dist-info"
    files = {
        "tool.pth": str(pathlib.Path("src").resolve()),
        f"{info}/METADATA": "Metadata-Version: 2.1\\nName: tool\\nVersion: 1.0\\n",
        f"{info}/WHEEL": "Wheel-Version: 1.0\\nRoot-Is-Purelib: true\\nTag: py3-none-any\\n",
    }
    with zipfile.ZipFile(pathlib.Path(folder) / name, "w") as wheel:
        for file, content in files.items():
            wheel.writestr(file, content)
        wheel.writestr(f"{info}/RECORD", "".join(f"{file},,\\n" for file in [*files, f"{info}/RECORD"]))
    return name
"""

MEMBER = """
[build-system]
requires = []
build-backend = "backend"
backend-path = ["."]

[project]
name = "tool"
version = "1.0"
requires-python = ">=3.11"
"""

WORKSPACE = """
[project]
name = "checkout"
version = "0"
requires-python = ">=3.11"
dependencies = ["tool"]

[tool.uv]
package = false

[tool.uv.workspace]
members = ["tool"]

[tool.uv.sources]
tool = { workspace = true }
"""


class PrepareBuildPython(Protocol):
    CannotSynchronizeError: type[Exception]

    def synchronize(self, workspace: Path) -> bool: ...


def load() -> PrepareBuildPython:
    spec = importlib.util.spec_from_file_location("prepare_build_python", SCRIPT)
    assert spec is not None
    assert spec.loader is not None
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return cast(PrepareBuildPython, module)


@unittest.skipUnless(shutil.which("uv"), "uv is not installed")
class BuildPythonTests(unittest.TestCase):
    def setUp(self) -> None:
        folder = tempfile.TemporaryDirectory(prefix="oxygen python ")
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name).resolve()
        self.tested = load()
        self.write("pyproject.toml", WORKSPACE)
        self.write(".python-version", f"{sys.version_info.major}.{sys.version_info.minor}\n")
        self.write("tool/pyproject.toml", MEMBER)
        self.write("tool/backend.py", BACKEND)
        self.write("tool/src/tool.py", "")
        self.uv("venv", "--python", sys.executable, str(self.root / ".venv"))
        self.uv("lock", "--project", str(self.root))
        self.assertTrue(self.tested.synchronize(self.root))

    def write(self, name: str, content: str) -> None:
        path = self.root / name
        path.parent.mkdir(exist_ok=True)
        path.write_text(content, encoding="utf-8", newline="\n")

    def uv(self, *arguments: str) -> None:
        subprocess.run(["uv", *arguments, "--offline"], check=True, capture_output=True, cwd=self.root)

    def installed(self) -> list[Path]:
        return list((self.root / ".venv").rglob("tool-1.0.dist-info"))

    def test_an_environment_that_matches_is_left_alone(self) -> None:
        self.assertEqual(len(self.installed()), 1)
        self.assertFalse(self.tested.synchronize(self.root))

    def test_a_manifest_that_git_has_written_again_is_repaired(self) -> None:
        manifest = self.root / "tool/pyproject.toml"
        later = manifest.stat().st_mtime + 60
        os.utime(manifest, (later, later))
        self.assertTrue(self.tested.synchronize(self.root))
        self.assertFalse(self.tested.synchronize(self.root))

    def test_a_missing_package_is_installed(self) -> None:
        shutil.rmtree(self.installed()[0])
        self.assertTrue(self.tested.synchronize(self.root))
        self.assertEqual(len(self.installed()), 1)

    def test_a_lock_that_does_not_fit_is_reported_and_not_changed(self) -> None:
        lock = (self.root / "uv.lock").read_bytes()
        self.write("tool/pyproject.toml", MEMBER.replace('"1.0"', '"2.0"'))
        with self.assertRaisesRegex(self.tested.CannotSynchronizeError, "(?s)cannot update it: .*uv lock"):
            self.tested.synchronize(self.root)
        self.assertEqual((self.root / "uv.lock").read_bytes(), lock)

    def test_a_package_that_does_not_build_is_reported(self) -> None:
        self.write("tool/backend.py", "raise RuntimeError('broken backend')")
        self.write("tool/pyproject.toml", MEMBER + "\n# changed\n")
        shutil.rmtree(self.installed()[0])
        with self.assertRaisesRegex(self.tested.CannotSynchronizeError, "broken backend"):
            self.tested.synchronize(self.root)

    def test_another_python_is_asked_for_and_nothing_is_removed(self) -> None:
        self.write(".python-version", "3.11\n")
        with self.assertRaisesRegex(self.tested.CannotSynchronizeError, "asks for 3.11"):
            self.tested.synchronize(self.root)
        self.assertEqual(len(self.installed()), 1)


if __name__ == "__main__":
    unittest.main()
