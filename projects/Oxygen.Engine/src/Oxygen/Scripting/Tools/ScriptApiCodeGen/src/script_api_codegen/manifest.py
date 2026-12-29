# ===-----------------------------------------------------------------------===#
# Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
# copy at https://opensource.org/licenses/BSD-3-Clause.
# SPDX-License-Identifier: BSD-3-Clause
# ===-----------------------------------------------------------------------===#

"""Knows from what the versioned files were made, without reading any C++.

With the manifest, a build can tell that nothing has changed. Only then does it
do without Clang.
"""

# pyright: strict

from __future__ import annotations

import hashlib
import json
from collections.abc import Iterable, Mapping
from dataclasses import dataclass
from pathlib import Path
from typing import Any, cast

_PACKAGE = Path(__file__).parent


@dataclass(frozen=True)
class Manifest:
    """The hashes of what was read and written, by path below the root."""

    generator: str
    sources: Mapping[str, str]
    outputs: Mapping[str, str]

    @staticmethod
    def of(
        root: Path, sources: Iterable[Path], outputs: Mapping[Path, str]
    ) -> Manifest:
        """Describes files as they are now, and outputs as they will be."""
        return Manifest(
            generator=generator_digest(),
            sources={_key(root, path): _file_digest(path) for path in sources},
            outputs={_key(root, p): _digest(t.encode()) for p, t in outputs.items()},
        )

    @staticmethod
    def load(path: Path) -> Manifest | None:
        """Nothing when it is missing or damaged, as after a merge."""
        try:
            data = cast(dict[str, Any], json.loads(path.read_text(encoding="utf-8")))
            return Manifest(
                generator=str(data["generator"]),
                sources=dict(data["sources"]),
                outputs=dict(data["outputs"]),
            )
        except (OSError, ValueError, KeyError, TypeError):
            return None

    def dump(self) -> str:
        """The text of the versioned file."""
        data = {
            "about": "What the script API was generated from. Do not edit.",
            "generator": self.generator,
            "sources": dict(sorted(self.sources.items())),
            "outputs": dict(sorted(self.outputs.items())),
        }
        return json.dumps(data, indent=2) + "\n"

    def first_change(self, root: Path, headers: Iterable[Path]) -> str | None:
        """What is different now, in words; nothing when all is as it was."""
        if self.generator != generator_digest():
            return "ScriptApiCodeGen has changed"
        for header in headers:
            if _key(root, header) not in self.sources:
                return f"{_key(root, header)} is new"
        for files, change in (
            (self.sources, "has changed"),
            (self.outputs, "is not as it was generated"),
        ):
            for name, digest in files.items():
                if not (root / name).is_file():
                    return f"{name} is gone"
                if _file_digest(root / name) != digest:
                    return f"{name} {change}"
        return None


def generator_digest() -> str:
    """Changes with every module of the generator that can change its output."""
    modules = sorted(_PACKAGE.glob("*.py"))
    return _digest(b"".join(_normalized(module) for module in modules))


def _key(root: Path, path: Path) -> str:
    return path.resolve().relative_to(root.resolve()).as_posix()


def _normalized(path: Path) -> bytes:
    # A checkout with other line endings is still the same file.
    return path.read_bytes().replace(b"\r\n", b"\n")


def _file_digest(path: Path) -> str:
    return _digest(_normalized(path))


def _digest(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()
