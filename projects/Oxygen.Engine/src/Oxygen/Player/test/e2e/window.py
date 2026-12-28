# pyright: strict
"""The window of the player, and other programs, as Windows knows them."""

import ctypes
import os
import signal
import subprocess
from ctypes import wintypes
from typing import Any

from PIL import Image

NO_SIZE, NO_ORDER, NO_FOCUS = 0x1, 0x4, 0x10
CLIENT_AREA, WITH_GPU_CONTENT = 0x1, 0x2
PIXEL_AWARE = ctypes.c_void_p(-4)
MARGIN = 40

user32 = ctypes.WinDLL("user32")
gdi32 = ctypes.WinDLL("gdi32")
for function, result in (
    (user32.GetWindowDC, wintypes.HDC),
    (gdi32.CreateCompatibleDC, wintypes.HDC),
    (gdi32.CreateCompatibleBitmap, wintypes.HBITMAP),
    (gdi32.SelectObject, wintypes.HGDIOBJ),
):
    function.restype = result

MonitorCallback = ctypes.WINFUNCTYPE(
    wintypes.BOOL,
    wintypes.HMONITOR,
    wintypes.HDC,
    ctypes.POINTER(wintypes.RECT),
    wintypes.LPARAM,
)
WindowCallback = ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)


def find(pid: int) -> int | None:
    """The visible window of a program; none when it has none yet."""
    windows: list[int] = []

    def on_window(window: int, _data: int) -> bool:
        owner = wintypes.DWORD()
        handle = wintypes.HWND(window)
        user32.GetWindowThreadProcessId(handle, ctypes.byref(owner))
        if owner.value == pid and user32.IsWindowVisible(handle):
            windows.append(window)
        return True

    user32.EnumWindows(WindowCallback(on_window), 0)
    return windows[0] if windows else None


def move_to_display(window: int, display: int) -> None:
    """Puts a window on a display, 1 being the main one, without giving it the focus."""
    corners: list[tuple[int, int]] = []

    def on_monitor(_monitor: int, _context: int, area: Any, _data: int) -> bool:
        corners.append((int(area[0].left), int(area[0].top)))
        return True

    user32.SetThreadDpiAwarenessContext(PIXEL_AWARE)
    user32.EnumDisplayMonitors(None, None, MonitorCallback(on_monitor), 0)
    # The corner of the main display is the origin.
    corners.sort(key=lambda corner: corner != (0, 0))
    if display > len(corners):
        raise ValueError(f"there is no display {display}, only {len(corners)}")
    left, top = corners[display - 1]
    user32.SetWindowPos(
        wintypes.HWND(window),
        None,
        left + MARGIN,
        top + MARGIN,
        0,
        0,
        NO_SIZE | NO_ORDER | NO_FOCUS,
    )


def photograph(window: int) -> Image.Image:
    """What the window shows, with the debug UI."""
    user32.SetThreadDpiAwarenessContext(PIXEL_AWARE)
    handle = wintypes.HWND(window)
    area = wintypes.RECT()
    user32.GetClientRect(handle, ctypes.byref(area))
    width, height = area.right, area.bottom
    screen = wintypes.HDC(user32.GetWindowDC(handle))
    memory = wintypes.HDC(gdi32.CreateCompatibleDC(screen))
    bitmap = wintypes.HBITMAP(gdi32.CreateCompatibleBitmap(screen, width, height))
    gdi32.SelectObject(memory, bitmap)
    user32.PrintWindow(handle, memory, CLIENT_AREA | WITH_GPU_CONTENT)
    # A BITMAPINFOHEADER for 32 bits a pixel; the negative height puts row 0 on top.
    header = (ctypes.c_int32 * 10)(40, width, -height, 1 | 32 << 16)
    pixels = (ctypes.c_char * (width * height * 4))()
    gdi32.GetDIBits(memory, bitmap, 0, height, pixels, header, 0)
    gdi32.DeleteObject(bitmap)
    gdi32.DeleteDC(memory)
    user32.ReleaseDC(handle, screen)
    return Image.frombuffer(
        "RGB", (width, height), bytes(pixels), "raw", "BGRX", 0, 1
    ).copy()


def programs(name: str) -> set[int]:
    """The numbers of the programs that run with this name."""
    listed = subprocess.run(
        ["tasklist", "/fo", "csv", "/nh", "/fi", f"imagename eq {name}"],
        capture_output=True,
        text=True,
        check=True,
    ).stdout
    rows = (
        line.split('","')
        for line in listed.splitlines()
        if line.startswith(f'"{name}"')
    )
    return {int(row[1]) for row in rows}


def end_program(pid: int) -> None:
    os.kill(pid, signal.SIGTERM)
