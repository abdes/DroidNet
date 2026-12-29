"""Prepare the Python environment of the build tools, and verify it.

A checkout has its own environment, `.venv` beside `uv.lock`. It is brought up to
date when it does not match the lock. The environment of an exported source build
belongs to Conan, and is only verified.
"""

import hashlib
import importlib
import json
import os
import shutil
import site
import subprocess
import sys
import tomllib
from pathlib import Path


class CannotSynchronizeError(Exception):
    """The environment of the checkout is out of date, and stays so."""


def _reason(output: str) -> str:
    """What uv says about a failure, without the steps before it."""
    start = output.find("error:")
    return (output if start < 0 else output[start + len("error:") :]).strip()


def synchronize(workspace: Path) -> bool:
    """Make the environment of a checkout match its lock.

    Return whether anything had to change. `uv.lock` never does.
    """
    environment = workspace / ".venv"
    uv = shutil.which("uv")
    if uv is None:
        raise CannotSynchronizeError("uv is not on the PATH")
    # The workspace is named, since a sync in the folder of a member keeps only
    # what this member needs.
    command = [
        uv,
        "sync",
        "--project",
        str(workspace),
        "--locked",
        "--no-python-downloads",
        "--no-active",
    ]

    def run(*options: str) -> subprocess.CompletedProcess[str]:
        return subprocess.run(
            [*command, *options],
            check=False,
            capture_output=True,
            encoding="utf-8",
            errors="replace",
            env={**os.environ, "UV_PROJECT_ENVIRONMENT": str(environment)},
        )

    if run("--check", "--offline").returncode == 0:
        return False

    # For another Python, uv replaces the whole environment. This program runs in
    # it, so that would leave half of it.
    wanted = (workspace / ".python-version").read_text(encoding="utf-8").strip()
    settings = (environment / "pyvenv.cfg").read_text(encoding="utf-8")
    versions = [
        value.strip()
        for name, _, value in (line.partition("=") for line in settings.splitlines())
        if name.strip() == "version_info"
    ]
    if not any(f"{version}.".startswith(f"{wanted}.") for version in versions):
        raise CannotSynchronizeError(
            f"{environment} has Python {', '.join(versions)}, and .python-version asks "
            f"for {wanted}. Close the programs that use it, and run "
            f'`uv sync --project "{workspace}" --locked --no-active`'
        )

    synchronized = run()
    if synchronized.returncode != 0:
        raise CannotSynchronizeError(
            f"{environment} is out of date, and uv cannot update it: "
            f"{_reason(synchronized.stderr)}"
        )
    return True


def check(source: Path, requirements: Path, tests: bool) -> dict:
    source = source.resolve()
    workspace = None
    repaired = False
    inputs = [Path(__file__).resolve()]
    for directory in (source, *source.parents):
        manifest = directory / "pyproject.toml"
        if not (directory / "uv.lock").is_file() or not manifest.is_file():
            continue
        metadata = tomllib.loads(manifest.read_text(encoding="utf-8"))
        if "workspace" in metadata.get("tool", {}).get("uv", {}):
            workspace = directory
            inputs.extend((manifest, directory / ".python-version"))
            for member in metadata["tool"]["uv"]["workspace"]["members"]:
                inputs.extend(p / "pyproject.toml" for p in directory.glob(member))
            break
    if workspace:
        environment = workspace / ".venv"
        if Path(sys.prefix).resolve() != environment.resolve():
            raise ValueError(f"Python must come from {environment}, not {sys.prefix}")
        repaired = synchronize(workspace)
    else:
        inputs.extend(
            (
                requirements,
                requirements.with_name("build-backends.txt"),
                source / ".python-version",
            )
        )
        receipt = json.loads(
            (Path(sys.prefix) / "oxygen-build-tools.json").read_text(encoding="utf-8")
        )
        if (
            receipt["requirements_sha256"]
            != hashlib.sha256(
                requirements.read_bytes()
                + requirements.with_name("build-backends.txt").read_bytes()
            ).hexdigest()
        ):
            raise ValueError(
                "Exported build-tool requirements changed since provisioning"
            )
        for relative, digest in receipt["pyprojects"].items():
            inputs.append(source / relative)
            if digest != hashlib.sha256((source / relative).read_bytes()).hexdigest():
                raise ValueError(
                    f"Python tool metadata changed since provisioning: {relative}"
                )
        version = (source / ".python-version").read_text(encoding="utf-8").strip()
        if version != f"{sys.version_info.major}.{sys.version_info.minor}":
            raise ValueError(
                f"Exported build tools require Python {version}, "
                f"not {sys.version.split()[0]}"
            )
    if repaired:
        # What is new in the environment is not known to this process yet.
        for directory in site.getsitepackages():
            site.addsitedir(directory)
        importlib.invalidate_caches()
    for name, relative in (
        ("bindless_codegen", "src/Oxygen/Core/Tools/BindlessCodeGen"),
        ("unicode_codegen", "src/Oxygen/Content/Tools/UnicodeCodeGen"),
        ("scene_schema_codegen", "src/Oxygen/Data/Tools/SceneSchemaCodeGen"),
        ("script_api_codegen", "src/Oxygen/Scripting/Tools/ScriptApiCodeGen"),
    ):
        module = importlib.import_module(name)
        if module.__file__ is None:
            raise ValueError(
                f"{name} has no __file__ attribute; cannot verify checkout"
            )

        module_path = Path(module.__file__).resolve()
        if not module_path.is_relative_to((source / relative).resolve()):
            raise ValueError(
                f"{name} belongs to a different checkout: {module.__file__}"
            )

        importlib.import_module(f"{name}.cli")
    for name in ("yaml", "jsonschema", *(("pytest",) if tests else ())):
        importlib.import_module(name)
    lockfile = workspace / "uv.lock" if workspace else requirements
    return {
        "lockfile": lockfile.as_posix(),
        "repaired": repaired,
        "inputs": sorted({p.as_posix() for p in (*inputs, lockfile)}),
    }


if __name__ == "__main__":
    try:
        print(
            json.dumps(
                check(
                    Path(sys.argv[1]),
                    Path(sys.argv[2]),
                    sys.argv[3].upper() in ("ON", "TRUE", "1"),
                )
            )
        )
    except CannotSynchronizeError as error:
        raise SystemExit(f"Python build tools are not ready: {error}") from error
    except (
        OSError,
        ValueError,
        KeyError,
        ImportError,
        subprocess.CalledProcessError,
    ) as error:
        raise SystemExit(
            f"Python build tools are not ready: {error}. "
            "Run build-tree generate <profile> "
            "(or repeat conan install for an exported build)."
        ) from error
