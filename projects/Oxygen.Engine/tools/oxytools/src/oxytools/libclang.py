"""Finds and loads libclang, for the tools that read C++."""

from __future__ import annotations

import os
from pathlib import Path

from oxytools.common import ToolError


def load_clang(library: str | None = None):
    """The bindings of libclang, and an index made with them."""
    import clang.cindex as clang

    if library:
        file = Path(library).resolve()
        if not file.is_file():
            raise ToolError(f"Missing libclang library: {file}")
        if clang.Config.loaded and Path(clang.conf.get_filename()).resolve() != file:
            raise ToolError(
                "A different libclang is already loaded; start a new process "
                "to select another library"
            )
    if not clang.Config.loaded:
        if library:
            clang.Config.set_library_file(str(file))
        elif os.name == "nt" and not clang.Config.library_file:
            file = (
                Path(os.environ.get("PROGRAMFILES", "C:/Program Files"))
                / "LLVM/bin/libclang.dll"
            )
            if file.is_file():
                clang.Config.set_library_file(str(file))
    try:
        return clang, clang.Index.create()
    except clang.LibclangError as error:
        raise ToolError(
            f"Cannot load a compatible libclang; use --libclang-file PATH. {error}"
        ) from error
