"""Writes the 16-bit grey ramp that shows a texture keeping its precision.

`PrecisionRamp.png` is a 16-bit grey PNG whose values rise left to right from
black to 8/255. Eight bits hold nine of those values, so a texture cooked to
RGBA8 shows nine bands; cooked to RGBA16 it keeps every 16-bit step and reads
as a smooth ramp. The TexturePrecision example shows both side by side. It
writes the image into Content/SourceMedia/Images/TexturePrecision/:

    python Tools/Generators/PrecisionRamp.py
"""

import pathlib
import struct
import zlib

WIDTH = 1024
HEIGHT = 32
# The ramp's top value, 8/255, in 16-bit steps.
TOP = round(8 / 255 * 65535)


def png_chunk(kind: bytes, data: bytes) -> bytes:
    """One PNG chunk with its length and CRC."""
    crc = zlib.crc32(kind + data) & 0xFFFFFFFF
    return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", crc)


def ramp_row() -> bytes:
    """One row of the ramp: big-endian 16-bit grey, black to TOP."""
    row = bytearray()
    for x in range(WIDTH):
        row.extend(struct.pack(">H", round(x * TOP / (WIDTH - 1))))
    return bytes(row)


def write_png(path: pathlib.Path) -> None:
    """Writes the ramp as a 16-bit grey PNG, every row alike."""
    row = b"\x00" + ramp_row()  # no filter
    header = struct.pack(">IIBBBBB", WIDTH, HEIGHT, 16, 0, 0, 0, 0)
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(
        b"\x89PNG\r\n\x1a\n"
        + png_chunk(b"IHDR", header)
        + png_chunk(b"IDAT", zlib.compress(row * HEIGHT, 9))
        + png_chunk(b"IEND", b"")
    )


def main() -> None:
    # This script is Tools/Generators/PrecisionRamp.py in the examples project.
    images = (
        pathlib.Path(__file__).resolve().parents[2]
        / "Content/SourceMedia/Images/TexturePrecision"
    )
    write_png(images / "PrecisionRamp.png")


if __name__ == "__main__":
    main()
