"""Atomic file replacement shared by developer tools."""

import os
import tempfile
from pathlib import Path


def atomic_write(
    path: Path, content: bytes, mode: int, *, expected: bytes | None = None
) -> None:
    descriptor, name = tempfile.mkstemp(prefix=".oxytools-", dir=path.parent)
    temporary = Path(name)
    try:
        with os.fdopen(descriptor, "wb") as stream:
            stream.write(content)
            stream.flush()
            os.fsync(stream.fileno())
        temporary.chmod(mode)
        if expected is not None and path.read_bytes() != expected:
            # Not at the top: `common` needs installed packages, and the engine build
            # writes files without them.
            from .common import ToolError

            raise ToolError(f"Contents changed before replacement: {path}")
        temporary.replace(path)
    finally:
        temporary.unlink(missing_ok=True)
