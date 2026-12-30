# ===-----------------------------------------------------------------------===#
# Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
# copy at https://opensource.org/licenses/BSD-3-Clause.
# SPDX-License-Identifier: BSD-3-Clause
# ===-----------------------------------------------------------------------===#

"""Command line of ScriptApiCodeGen, run by the build of Scripting."""

# pyright: strict

from __future__ import annotations

import argparse
import os
import sys
from collections.abc import Mapping, Sequence
from dataclasses import dataclass
from pathlib import Path

from . import model, writer
from .manifest import Manifest

_TAG = "[ScriptApiCodeGen]"


class ClangMissingError(Exception):
    """The API has to be read, and there is nothing to read it with."""


@dataclass(frozen=True)
class Job:
    """What to read, and where to write."""

    source_root: Path
    headers: tuple[Path, ...]
    api_dir: Path
    bindings_dir: Path
    arguments: tuple[str, ...]
    libclang: str | None

    @property
    def manifest(self) -> Path:
        """The versioned list of what was read and written."""
        return self.api_dir / "Generated.Manifest.json"


def run(job: Job) -> list[Path]:
    """Brings the generated files up to date, and returns those it wrote.

    It reads C++ only when the manifest says that something has changed. When
    anything goes wrong, every file is as before.
    """
    previous = Manifest.load(job.manifest)
    change = (
        previous.first_change(job.source_root, job.headers)
        if previous
        else "there is no manifest"
    )
    if change is None:
        return []

    api = _read(job, change)
    outputs = _render(job, api)
    manifest = Manifest.of(job.source_root, api.sources, outputs)
    written = _write({**outputs, job.manifest: manifest.dump()})
    if previous is not None:
        for name in previous.outputs.keys() - manifest.outputs.keys():
            (job.source_root / name).unlink(missing_ok=True)
    return written


def _read(job: Job, change: str) -> model.Api:
    try:
        from oxytools.common import ToolError

        from . import reader
    except ImportError as error:
        raise ClangMissingError(f"{change}. {_how_to_get_clang(error)}") from error
    try:
        return reader.read(job.headers, job.source_root, job.arguments, job.libclang)
    except ToolError as error:
        raise ClangMissingError(f"{change}. {_how_to_get_clang(error)}") from error


def _how_to_get_clang(error: Exception) -> str:
    return (
        "The names for scripts have to be written again, and this takes Clang: "
        f"install LLVM 23 and build again ({error})"
    )


def _render(job: Job, api: model.Api) -> dict[Path, str]:
    root, bindings_dir = job.source_root, job.bindings_dir
    outputs = {
        job.api_dir / writer.DECLARATIONS_FILE: writer.render_declarations(
            api.headers, root, bindings_dir
        )
    }
    for header in api.headers:
        outputs[writer.names_file(header.path)] = writer.render_names(
            header, root, bindings_dir
        )
        outputs[writer.bindings_file(header.path)] = writer.render_bindings(
            header, root, job.api_dir, bindings_dir
        )
    return outputs


def _write(files: Mapping[Path, str]) -> list[Path]:
    """Replaces the files whose text is different, all of them at the end."""
    pending: list[tuple[Path, Path]] = []
    try:
        for path, text in files.items():
            data = text.encode("utf-8")
            if path.is_file() and path.read_bytes() == data:
                continue
            temporary = path.with_name(f"{path.name}.{os.getpid()}.tmp")
            pending.append((temporary, path))
            temporary.write_bytes(data)
        for temporary, path in pending:
            temporary.replace(path)
    finally:
        for temporary, _ in pending:
            temporary.unlink(missing_ok=True)
    return [path for _, path in pending]


def _write_depfile(depfile: Path, target: str, job: Job) -> None:
    """Tells the build which headers of the engine to watch."""
    manifest = Manifest.load(job.manifest)
    names = sorted(manifest.sources) if manifest else []
    paths = [_escaped((job.source_root / name).as_posix()) for name in names]
    depfile.parent.mkdir(parents=True, exist_ok=True)
    depfile.write_text(
        f"{_escaped(target)}: " + " \\\n  ".join(paths) + "\n",
        encoding="utf-8",
        newline="\n",
    )


def _escaped(path: str) -> str:
    return path.replace(" ", "\\ ")


def _parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(prog="script_api_codegen", description=__doc__)
    parser.add_argument(
        "--source-root", required=True, type=Path, help="folder that includes begin at"
    )
    parser.add_argument(
        "--header",
        required=True,
        action="append",
        type=Path,
        dest="headers",
        help="header of the script API; give it once for each",
    )
    parser.add_argument(
        "--api-dir", required=True, type=Path, help="folder of the script API"
    )
    parser.add_argument(
        "--bindings-dir", required=True, type=Path, help="folder of the machinery"
    )
    parser.add_argument(
        "--arguments-file",
        required=True,
        type=Path,
        help="file with the arguments for Clang, one on each line",
    )
    parser.add_argument("--libclang-file", help="libclang to use, instead of LLVM's")
    parser.add_argument("--depfile", type=Path, help="dependency file to write")
    parser.add_argument("--depfile-target", help="target named in the depfile")
    return parser


def main(argv: Sequence[str] | None = None) -> int:
    """Generates what is out of date, and says what it did."""
    parser = _parser()
    args = parser.parse_args(argv)
    if (args.depfile is None) != (args.depfile_target is None):
        parser.error("--depfile and --depfile-target belong together")
    arguments_file: Path = args.arguments_file
    source_root: Path = args.source_root
    headers: list[Path] = args.headers
    api_dir: Path = args.api_dir
    bindings_dir: Path = args.bindings_dir
    job = Job(
        source_root=source_root.resolve(),
        headers=tuple(header.resolve() for header in headers),
        api_dir=api_dir.resolve(),
        bindings_dir=bindings_dir.resolve(),
        arguments=tuple(
            line
            for line in arguments_file.read_text(encoding="utf-8").splitlines()
            if line
        ),
        libclang=args.libclang_file,
    )
    try:
        written = run(job)
    except model.ApiError as error:
        print(error, file=sys.stderr)
        return 1
    except ClangMissingError as error:
        print(f"{_TAG} error: {error}", file=sys.stderr)
        return 1
    if args.depfile is not None:
        _write_depfile(args.depfile, args.depfile_target, job)
    for path in written:
        print(f"{_TAG} Wrote {path.relative_to(job.source_root).as_posix()}")
    if not written:
        print(f"{_TAG} Up to date")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
