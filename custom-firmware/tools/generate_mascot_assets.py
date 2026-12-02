#!/usr/bin/env python3
"""Generate Flipper-Zero-style 64x48 1-bit pixel art for Senti (Sentinel Cyber-Owl).

Outputs:
  1. C++ PROGMEM U8g2 XBM header: custom-firmware/include/ui/mascot_assets.h
     (LSB-first per byte, 8 bytes/row x 48 rows = 384 bytes/frame, UNIT_TEST safe)
  2. Visual verification storyboard PNG + animated preview GIF to:
     - Optional output directories passed via --preview-dir (multiple allowed)

Zero external dependencies beyond Python 3.11+ and Pillow (PIL).
All sprites are plotted on an exact 64x48 integer 1-bit grid (no blurring/anti-aliasing).
"""

from __future__ import annotations

import argparse
import pathlib
import sys
from dataclasses import dataclass
from typing import Callable, Dict, Iterable, List, Sequence, Tuple

from PIL import Image, ImageDraw

WIDTH = 64
HEIGHT = 48
BYTES_PER_ROW = WIDTH // 8
FRAME_BYTES = BYTES_PER_ROW * HEIGHT  # 384

# Crisp 3x5 and 4x5 pixel glyphs (no blurry TrueType rasterization in 64x48 frames)
GLYPHS: Dict[str, Tuple[str, ...]] = {
    "Z_BIG": (
        "####",
        "...#",
        "..#.",
        ".#..",
        "####",
    ),
    "Z_SMALL": (
        "###",
        "..#",
        ".#.",
        "###",
    ),
    "Z_TINY": (
        "##.",
        ".#.",
        ".##",
    ),
    "BANG": (
        "##",
        "##",
        "##",
        "..",
        "##",
    ),
    "STAR_BIG": (
        "..#..",
        "..#..",
        "#####",
        "..#..",
        "..#..",
    ),
    "STAR_SM": (
        ".#.",
        "###",
        ".#.",
    ),
    "BLE_RUNE": (
        "..#..",
        "..##.",
        "#.#.#",
        ".##..",
        "..#..",
        ".##..",
        "#.#.#",
        "..##.",
        "..#..",
    ),
    "HEART": (
        ".#.#.",
        "#####",
        "#####",
        ".###.",
        "..#..",
    ),
    "S3_S": (
        ".###",
        "#...",
        ".##.",
        "...#",
        "###.",
    ),
    "S3_3": (
        "###.",
        "...#",
        ".##.",
        "...#",
        "###.",
    ),
    "PROMPT_GT": (
        "#..",
        ".#.",
        "..#",
        ".#.",
        "#..",
    ),
    "BAT_ICON": (
        "#########..",
        "#.......#..",
        "#.......###",
        "#.......###",
        "#.......#..",
        "#########..",
    ),
    "SAT_BODY": (
        "###...#...###",
        "###.#####.###",
        "###..###..###",
        "......#......",
    ),
    "WIFI_DOT": (
        ".#.",
        "###",
        ".#.",
    ),
    "SHIELD_ALERT": (
        ".#######.",
        "#.......#",
        "#..###..#",
        "#..###..#",
        "#..###..#",
        ".#.....#.",
        ".#..#..#.",
        "..#...#..",
        "...###...",
    ),
}

# Crisp 3x5 uppercase pixel font for GIF HUD banners & storyboard labels
FONT_3X5: Dict[str, Tuple[str, ...]] = {
    "A": (".#.", "#.#", "###", "#.#", "#.#"),
    "B": ("##.", "#.#", "##.", "#.#", "##."),
    "C": (".##", "#..", "#..", "#..", ".##"),
    "D": ("##.", "#.#", "#.#", "#.#", "##."),
    "E": ("###", "#..", "##.", "#..", "###"),
    "F": ("###", "#..", "##.", "#..", "#.."),
    "G": (".##", "#..", "#.#", "#.#", ".##"),
    "H": ("#.#", "#.#", "###", "#.#", "#.#"),
    "I": ("###", ".#.", ".#.", ".#.", "###"),
    "J": ("..#", "..#", "..#", "#.#", ".#."),
    "K": ("#.#", "#.#", "##.", "#.#", "#.#"),
    "L": ("#..", "#..", "#..", "#..", "###"),
    "M": ("#.#", "###", "###", "#.#", "#.#"),
    "N": ("###", "#.#", "#.#", "#.#", "#.#"),
    "O": (".#.", "#.#", "#.#", "#.#", ".#."),
    "P": ("##.", "#.#", "##.", "#..", "#.."),
    "Q": (".#.", "#.#", "#.#", ".##", "..#"),
    "R": ("##.", "#.#", "##.", "#.#", "#.#"),
    "S": (".##", "#..", ".#.", "..#", "##."),
    "T": ("###", ".#.", ".#.", ".#.", ".#."),
    "U": ("#.#", "#.#", "#.#", "#.#", "###"),
    "V": ("#.#", "#.#", "#.#", ".#.", ".#."),
    "W": ("#.#", "#.#", "###", "###", "#.#"),
    "X": ("#.#", "#.#", ".#.", "#.#", "#.#"),
    "Y": ("#.#", "#.#", ".#.", ".#.", ".#."),
    "Z": ("###", "..#", ".#.", "#..", "###"),
    "0": ("###", "#.#", "#.#", "#.#", "###"),
    "1": (".#.", "##.", ".#.", ".#.", "###"),
    "2": ("###", "..#", "###", "#..", "###"),
    "3": ("###", "..#", ".##", "..#", "###"),
    "4": ("#.#", "#.#", "###", "..#", "..#"),
    "5": ("###", "#..", "###", "..#", "###"),
    "6": (".##", "#..", "###", "#.#", "###"),
    "7": ("###", "..#", ".#.", ".#.", ".#."),
    "8": ("###", "#.#", "###", "#.#", "###"),
    "9": ("###", "#.#", "###", "..#", "##."),
    "_": ("...", "...", "...", "...", "###"),
    "-": ("...", "...", "###", "...", "..."),
    ":": ("...", ".#.", "...", ".#.", "..."),
    "!": (".#.", ".#.", ".#.", "...", ".#."),
    ".": ("...", "...", "...", "...", ".#."),
    "/": ("..#", "..#", ".#.", "#..", "#.."),
    "@": (".#.", "#.#", "###", "#..", ".##"),
    "[": ("##.", "#..", "#..", "#..", "##."),
    "]": (".##", "..#", "..#", "..#", ".##"),
    "(": (".#.", "#..", "#..", "#..", ".#."),
    ")": (".#.", "..#", "..#", "..#", ".#."),
    "+": ("...", ".#.", "###", ".#.", "..."),
    " ": ("...", "...", "...", "...", "..."),
}


class PixelCanvas:
    """Exact 1-bit pixel grid canvas supporting integer drawing primitives."""

    def __init__(self, width: int = WIDTH, height: int = HEIGHT) -> None:
        self.width = width
        self.height = height
        self.buf = [[0] * width for _ in range(height)]

    def set(self, x: int, y: int, val: int = 1) -> None:
        if 0 <= x < self.width and 0 <= y < self.height:
            self.buf[y][x] = 1 if val else 0

    def get(self, x: int, y: int) -> int:
        if 0 <= x < self.width and 0 <= y < self.height:
            return self.buf[y][x]
        return 0

    def hline(self, x0: int, x1: int, y: int, val: int = 1) -> None:
        if x0 > x1:
            x0, x1 = x1, x0
        for x in range(x0, x1 + 1):
            self.set(x, y, val)

    def vline(self, x: int, y0: int, y1: int, val: int = 1) -> None:
        if y0 > y1:
            y0, y1 = y1, y0
        for y in range(y0, y1 + 1):
            self.set(x, y, val)

    def rect(self, x: int, y: int, w: int, h: int, val: int = 1, fill: bool = False) -> None:
        if w <= 0 or h <= 0:
            return
        if fill:
            for yy in range(y, y + h):
                self.hline(x, x + w - 1, yy, val)
        else:
            self.hline(x, x + w - 1, y, val)
            self.hline(x, x + w - 1, y + h - 1, val)
            self.vline(x, y, y + h - 1, val)
            self.vline(x + w - 1, y, y + h - 1, val)

    def rrect(self, x: int, y: int, w: int, h: int, val: int = 1, fill: bool = False) -> None:
        """Crisp 1-pixel corner-chamfered rounded rectangle."""
        if w < 3 or h < 3:
            self.rect(x, y, w, h, val=val, fill=fill)
            return
        if fill:
            self.hline(x + 1, x + w - 2, y, val)
            for yy in range(y + 1, y + h - 1):
                self.hline(x, x + w - 1, yy, val)
            self.hline(x + 1, x + w - 2, y + h - 1, val)
        else:
            self.hline(x + 1, x + w - 2, y, val)
            self.hline(x + 1, x + w - 2, y + h - 1, val)
            self.vline(x, y + 1, y + h - 2, val)
            self.vline(x + w - 1, y + 1, y + h - 2, val)

    def line(self, x0: int, y0: int, x1: int, y1: int, val: int = 1) -> None:
        """Integer Bresenham line."""
        dx = abs(x1 - x0)
        sx = 1 if x0 < x1 else -1
        dy = -abs(y1 - y0)
        sy = 1 if y0 < y1 else -1
        err = dx + dy
        while True:
            self.set(x0, y0, val)
            if x0 == x1 and y0 == y1:
                break
            e2 = 2 * err
            if e2 >= dy:
                err += dy
                x0 += sx
            if e2 <= dx:
                err += dx
                y0 += sy

    def blit_pattern(self, x: int, y: int, rows: Sequence[str], val: int = 1, transparent: bool = True) -> None:
        for dy, row in enumerate(rows):
            for dx, ch in enumerate(row):
                if ch == "#":
                    self.set(x + dx, y + dy, val)
                elif not transparent:
                    self.set(x + dx, y + dy, 0 if val else 1)

    def blit_glyph(self, x: int, y: int, name: str, val: int = 1) -> None:
        self.blit_pattern(x, y, GLYPHS[name], val=val, transparent=True)

    def to_xbm_bytes(self) -> bytes:
        """Encode canvas to U8g2 XBM format (LSB-first per byte, row-major)."""
        out = bytearray()
        for y in range(self.height):
            for bx in range(self.width // 8):
                b = 0
                for bit in range(8):
                    if self.buf[y][bx * 8 + bit]:
                        b |= 1 << bit
                out.append(b)
        assert len(out) == FRAME_BYTES, f"Expected {FRAME_BYTES} bytes, got {len(out)}"
        return bytes(out)

    @staticmethod
    def from_xbm_bytes(data: bytes, width: int = WIDTH, height: int = HEIGHT) -> "PixelCanvas":
        c = PixelCanvas(width, height)
        bpr = width // 8
        for y in range(height):
            for bx in range(bpr):
                b = data[y * bpr + bx]
                for bit in range(8):
                    if (b >> bit) & 1:
                        c.set(bx * 8 + bit, y, 1)
        return c

    def to_pil_1bit(self) -> Image.Image:
        img = Image.new("1", (self.width, self.height), 0)
        px = img.load()
        for y in range(self.height):
            for x in range(self.width):
                px[x, y] = 1 if self.buf[y][x] else 0
        return img


def draw_perch(c: PixelCanvas, y: int = 44, x0: int = 6, x1: int = 57) -> None:
    """Draw Senti's crisp Flipper-style cyber perch rail."""
    c.hline(x0, x1, y, 1)
    c.set(x0 - 1, y - 1, 1)
    c.set(x0 - 1, y + 1, 1)
    c.set(x1 + 1, y - 1, 1)
    c.set(x1 + 1, y + 1, 1)
    # Subtle circuit/ground ticks below perch
    for tx in range(x0 + 4, x1 - 3, 10):
        c.set(tx, y + 1, 1)


def draw_senti(
    c: PixelCanvas,
    cx: int = 32,
    hy: int = 12,
    eye_mode: str = "normal",
    eye_sweep: int = 0,
    shades_glint: int = 0,
    l_wing: str = "tuck",
    r_wing: str = "tuck",
    l_ant: Tuple[int, int, bool] = (0, 0, False),
    r_ant: Tuple[int, int, bool] = (0, 0, False),
    breathe: int = 0,
    feet: str = "perch",
    slump: bool = False,
    head_tilt_y: int = 0,
    perch: bool = True,
) -> None:
    """Draw Senti the Sentinel Cyber-Owl at center cx, head top hy."""
    if perch:
        draw_perch(c, y=44, x0=5, x1=58)

    hy_eff = hy + head_tilt_y
    torso_h = 11 if slump else 14
    body_top = hy_eff + 13
    body_bot = body_top + torso_h

    # --- 1. Dual RF Ear-Antennas ---
    lax, lay, lglow = l_ant
    l_base_x, l_base_y = cx - 7, hy_eff + 1
    l_tip_x, l_tip_y = cx - 10 + lax, hy_eff - 5 + lay
    c.line(l_base_x, l_base_y, l_tip_x, l_tip_y, 1)
    c.line(l_base_x - 1, l_base_y, l_tip_x - 1, l_tip_y + 1, 1)
    c.rect(l_tip_x - 1, l_tip_y - 1, 2, 2, 1, fill=True)
    if lglow:
        c.set(l_tip_x - 2, l_tip_y - 2, 1)
        c.set(l_tip_x + 1, l_tip_y - 2, 1)
        c.set(l_tip_x - 2, l_tip_y + 1, 1)

    rax, ray, rglow = r_ant
    r_base_x, r_base_y = cx + 7, hy_eff + 1
    r_tip_x, r_tip_y = cx + 10 + rax, hy_eff - 5 + ray
    c.line(r_base_x, r_base_y, r_tip_x, r_tip_y, 1)
    c.line(r_base_x + 1, r_base_y, r_tip_x + 1, r_tip_y + 1, 1)
    c.rect(r_tip_x, r_tip_y - 1, 2, 2, 1, fill=True)
    if rglow:
        c.set(r_tip_x - 1, r_tip_y - 2, 1)
        c.set(r_tip_x + 2, r_tip_y - 2, 1)
        c.set(r_tip_x + 2, r_tip_y + 1, 1)

    # --- 2. Torso & Belly ---
    w_expand = 1 if breathe else 0
    # Clear interior and draw rounded owl body
    c.rrect(cx - 8 - w_expand, body_top, 17 + 2 * w_expand, torso_h, val=0, fill=True)
    # Torso side & bottom silhouette
    c.vline(cx - 8 - w_expand, body_top + 1, body_bot - 3, 1)
    c.vline(cx + 8 + w_expand, body_top + 1, body_bot - 3, 1)
    c.set(cx - 7 - w_expand, body_bot - 2, 1)
    c.set(cx + 7 + w_expand, body_bot - 2, 1)
    c.hline(cx - 6, cx + 6, body_bot - 1, 1)
    # Subtle tail feathers if jumping or normal
    if feet == "jump":
        c.line(cx - 2, body_bot, cx - 3, body_bot + 2, 1)
        c.line(cx, body_bot, cx, body_bot + 2, 1)
        c.line(cx + 2, body_bot, cx + 3, body_bot + 2, 1)

    # Chest cyber-owl sentinel emblem & feather accents
    chest_y = body_top + 3
    if not slump:
        # Sentinel diamond core
        c.set(cx, chest_y, 1)
        c.hline(cx - 1, cx + 1, chest_y + 1, 1)
        c.set(cx, chest_y + 2, 1)
        # Cute feather tufts
        c.hline(cx - 4, cx - 3, chest_y + 5, 1)
        c.hline(cx + 3, cx + 4, chest_y + 5, 1)
        c.hline(cx - 2, cx - 1, chest_y + 7, 1)
        c.hline(cx + 1, cx + 2, chest_y + 7, 1)
    else:
        c.hline(cx - 3, cx - 2, chest_y + 2, 1)
        c.hline(cx + 2, cx + 3, chest_y + 2, 1)

    # --- 3. Wings ---
    wy = body_top + 1
    # Left wing
    if l_wing == "tuck":
        c.vline(cx - 9 - w_expand, wy, wy + 6, 1)
        c.vline(cx - 10 - w_expand, wy + 1, wy + 5, 1)
        c.set(cx - 9 - w_expand, wy + 7, 1)
    elif l_wing == "out":
        c.line(cx - 8, wy + 1, cx - 13, wy + 4, 1)
        c.line(cx - 13, wy + 4, cx - 11, wy + 8, 1)
        c.line(cx - 11, wy + 8, cx - 8, wy + 7, 1)
        c.set(cx - 12, wy + 6, 1)
    elif l_wing == "up":
        c.line(cx - 8, wy + 2, cx - 14, wy - 4, 1)
        c.line(cx - 14, wy - 4, cx - 14, wy + 1, 1)
        c.line(cx - 14, wy + 1, cx - 9, wy + 5, 1)
        c.set(cx - 12, wy - 1, 1)
    elif l_wing == "salute":
        c.line(cx - 8, wy + 2, cx - 13, wy - 2, 1)
        c.line(cx - 13, wy - 2, cx - 10, wy - 5, 1)
        c.line(cx - 12, wy + 1, cx - 8, wy + 5, 1)
    elif l_wing == "type_up":
        c.line(cx - 8, wy + 1, cx - 12, wy - 1, 1)
        c.line(cx - 12, wy - 1, cx - 11, wy + 2, 1)
    elif l_wing == "type_down":
        c.line(cx - 8, wy + 2, cx - 12, wy + 4, 1)
        c.line(cx - 12, wy + 4, cx - 10, wy + 6, 1)

    # Right wing
    if r_wing == "tuck":
        c.vline(cx + 9 + w_expand, wy, wy + 6, 1)
        c.vline(cx + 10 + w_expand, wy + 1, wy + 5, 1)
        c.set(cx + 9 + w_expand, wy + 7, 1)
    elif r_wing == "out":
        c.line(cx + 8, wy + 1, cx + 13, wy + 4, 1)
        c.line(cx + 13, wy + 4, cx + 11, wy + 8, 1)
        c.line(cx + 11, wy + 8, cx + 8, wy + 7, 1)
        c.set(cx + 12, wy + 6, 1)
    elif r_wing == "up":
        c.line(cx + 8, wy + 2, cx + 14, wy - 4, 1)
        c.line(cx + 14, wy - 4, cx + 14, wy + 1, 1)
        c.line(cx + 14, wy + 1, cx + 9, wy + 5, 1)
        c.set(cx + 12, wy - 1, 1)
    elif r_wing == "salute":
        c.line(cx + 8, wy + 2, cx + 13, wy - 2, 1)
        c.line(cx + 13, wy - 2, cx + 10, wy - 5, 1)
        c.line(cx + 12, wy + 1, cx + 8, wy + 5, 1)
    elif r_wing == "point_r":
        c.hline(cx + 8, cx + 14, wy + 2, 1)
        c.hline(cx + 9, cx + 14, wy + 3, 1)
        c.set(cx + 13, wy + 4, 1)
    elif r_wing == "hold_r":
        c.line(cx + 8, wy + 2, cx + 13, wy + 1, 1)
        c.line(cx + 8, wy + 4, cx + 13, wy + 3, 1)
    elif r_wing == "type_up":
        c.line(cx + 8, wy + 1, cx + 12, wy - 1, 1)
        c.line(cx + 12, wy - 1, cx + 11, wy + 2, 1)
    elif r_wing == "type_down":
        c.line(cx + 8, wy + 2, cx + 12, wy + 4, 1)
        c.line(cx + 12, wy + 4, cx + 10, wy + 6, 1)

    # --- 4. Talons / Feet ---
    if feet == "perch":
        leg_y0 = body_bot
        leg_y1 = 42
        for fx in (cx - 4, cx + 4):
            c.vline(fx, leg_y0, leg_y1, 1)
            c.hline(fx - 1, fx + 1, 43, 1)
    elif feet == "jump":
        for fx in (cx - 4, cx + 4):
            c.vline(fx, body_bot, body_bot + 1, 1)
            c.set(fx - 1, body_bot + 2, 1)
            c.set(fx + 1, body_bot + 2, 1)

    # --- 5. Head & Recessed Cyber-Visor ---
    # Fill visor background 0 inside head bounds, then draw crisp 1 owl head frame
    c.rrect(cx - 9, hy_eff, 19, 14, val=0, fill=True)
    # Head outer rim
    c.hline(cx - 7, cx + 7, hy_eff, 1)
    c.hline(cx - 8, cx + 8, hy_eff + 1, 1)
    # Subtle owl brow V-dip at top center of visor
    c.hline(cx - 1, cx + 1, hy_eff + 2, 1)
    c.set(cx, hy_eff + 3, 1)
    # Sides
    c.vline(cx - 9, hy_eff + 2, hy_eff + 10, 1)
    c.vline(cx - 8, hy_eff + 2, hy_eff + 11, 1)
    c.vline(cx + 9, hy_eff + 2, hy_eff + 10, 1)
    c.vline(cx + 8, hy_eff + 2, hy_eff + 11, 1)
    # Lower cheeks & chin rim
    c.hline(cx - 7, cx + 7, hy_eff + 12, 1)
    c.hline(cx - 6, cx + 6, hy_eff + 13, 1)
    # Clear dark visor well inside head rim
    c.rrect(cx - 7, hy_eff + 3, 15, 9, val=0, fill=True)
    # Restore cute brow dip at top center
    c.set(cx, hy_eff + 3, 1)

    # --- 6. Beak ---
    by = hy_eff + 9
    c.hline(cx - 1, cx + 1, by, 1)
    c.set(cx, by + 1, 1)

    # --- 7. Expressive Eyes inside Visor ---
    # Visor inner width is 15px (cx-7 .. cx+7). Eyes are 6x5 at [cx-7..cx-2] and [cx+2..cx+7]
    # leaving a clean 3px gap at cx-1..cx+1 above the beak.
    ey = hy_eff + 4
    if eye_mode in ("normal", "glance_l", "glance_r", "look_up"):
        for ex in (cx - 7, cx + 2):
            c.rrect(ex, ey, 6, 5, val=1, fill=True)
            # 2x2 pupil inside 6x5 eye (2 is dead center!)
            px_off = 2
            py_off = 2
            if eye_mode == "glance_l":
                px_off, py_off = 0, 2
            elif eye_mode == "glance_r":
                px_off, py_off = 4, 2
            elif eye_mode == "look_up":
                px_off, py_off = 2, 0
            c.rect(ex + px_off, ey + py_off, 2, 2, val=0, fill=True)
            # Subtle 1px corneal highlight
            c.set(ex + px_off, ey + py_off, 1)
    elif eye_mode == "blink":
        c.hline(cx - 6, cx - 2, ey + 2, 1)
        c.hline(cx + 2, cx + 6, ey + 2, 1)
    elif eye_mode == "wink_r":
        # Left eye open normal, right eye blinking/winking closed
        c.rrect(cx - 7, ey, 6, 5, val=1, fill=True)
        c.rect(cx - 5, ey + 2, 2, 2, val=0, fill=True)
        c.set(cx - 5, ey + 2, 1)
        c.hline(cx + 2, cx + 6, ey + 2, 1)
    elif eye_mode == "wink_l":
        # Left eye blinking/winking closed, right eye open normal
        c.hline(cx - 6, cx - 2, ey + 2, 1)
        c.rrect(cx + 2, ey, 6, 5, val=1, fill=True)
        c.rect(cx + 4, ey + 2, 2, 2, val=0, fill=True)
        c.set(cx + 4, ey + 2, 1)
    elif eye_mode == "happy_wink":
        # Left eye happy ^, right eye crisp wink -
        ex = cx - 6
        c.set(ex + 2, ey + 1, 1)
        c.set(ex + 1, ey + 2, 1)
        c.set(ex + 3, ey + 2, 1)
        c.set(ex, ey + 3, 1)
        c.set(ex + 4, ey + 3, 1)
        c.hline(cx + 2, cx + 6, ey + 2, 1)
    elif eye_mode == "sleep":
        for ex in (cx - 6, cx + 2):
            c.set(ex, ey + 2, 1)
            c.set(ex + 4, ey + 2, 1)
            c.hline(ex + 1, ex + 3, ey + 3, 1)
    elif eye_mode == "happy":
        for ex in (cx - 6, cx + 2):
            c.set(ex + 2, ey + 1, 1)
            c.set(ex + 1, ey + 2, 1)
            c.set(ex + 3, ey + 2, 1)
            c.set(ex, ey + 3, 1)
            c.set(ex + 4, ey + 3, 1)
    elif eye_mode == "focused":
        # > < determined cyber eyes
        c.line(cx - 6, ey + 1, cx - 3, ey + 2, 1)
        c.line(cx - 6, ey + 3, cx - 3, ey + 2, 1)
        c.set(cx - 3, ey + 2, 1)
        c.line(cx + 6, ey + 1, cx + 3, ey + 2, 1)
        c.line(cx + 6, ey + 3, cx + 3, ey + 2, 1)
        c.set(cx + 3, ey + 2, 1)
    elif eye_mode == "wide":
        for ex in (cx - 7, cx + 2):
            c.rrect(ex, ey, 6, 5, val=1, fill=True)
            c.rect(ex + 2, ey + 1, 2, 2, val=0, fill=True)
    elif eye_mode == "shades":
        # Deal-with-it pixelated sunglasses across visor
        c.hline(cx - 7, cx + 7, ey + 1, 1)
        c.rect(cx - 7, ey + 1, 6, 4, 1, fill=True)
        c.rect(cx + 2, ey + 1, 6, 4, 1, fill=True)
        c.hline(cx - 1, cx + 1, ey + 2, 1)
        # Animated diagonal dark reflection across lenses
        for ex in (cx - 7, cx + 2):
            gx = shades_glint + 1
            for step in range(4):
                sx = ex + gx - step
                sy = ey + 1 + step
                if ex <= sx < ex + 6 and ey + 1 <= sy < ey + 5:
                    c.set(sx, sy, 0)
    elif eye_mode == "boot_sweep":
        # Visor power-on scanline bar with bright leading laser edge
        bar_w = max(2, min(15, eye_sweep))
        c.hline(cx - 7, cx - 7 + bar_w - 1, ey + 2, 1)
        if bar_w >= 8:
            c.hline(cx - 7, cx - 7 + bar_w - 1, ey + 3, 1)
        head_x = cx - 7 + bar_w - 1
        c.vline(head_x, ey + 1, ey + 4, 1)


def draw_wave_arc(c: PixelCanvas, ox: int, oy: int, r: int, direction: str = "up") -> None:
    """Draw clean crisp pixel arcs (without noisy trig gaps) for RF / Wi-Fi / NFC."""
    if direction == "up":
        w = max(1, r)
        c.hline(ox - w + 1, ox + w - 1, oy - r, 1)
        c.set(ox - w, oy - r + 1, 1)
        c.set(ox + w, oy - r + 1, 1)
    elif direction == "right":
        h = max(1, r)
        c.vline(ox + r, oy - h + 1, oy + h - 1, 1)
        c.set(ox + r - 1, oy - h, 1)
        c.set(ox + r - 1, oy + h, 1)
    elif direction == "left":
        h = max(1, r)
        c.vline(ox - r, oy - h + 1, oy + h - 1, 1)
        c.set(ox - r + 1, oy - h, 1)
        c.set(ox - r + 1, oy + h, 1)
    elif direction == "diag_ur":
        c.line(ox + r - 2, oy - r, ox + r, oy - r + 2, 1)
        c.set(ox + r - 3, oy - r, 1)
        c.set(ox + r, oy - r + 3, 1)


def draw_chevron_right(c: PixelCanvas, tip_x: int, cy: int, half_h: int) -> None:
    """Draw a crisp 1px-thick right-pointing '>' chevron centered at (tip_x, cy)."""
    for dy in range(-half_h, half_h + 1):
        c.set(tip_x - abs(dy), cy + dy, 1)


def draw_antenna_spark(c: PixelCanvas, tx: int, ty: int, side: int) -> None:
    """Draw crisp lightning spark rays radiating off an RF antenna tip (side=-1 left, +1 right)."""
    c.line(tx + side * 2, ty - 2, tx + side * 4, ty - 4, 1)
    c.set(tx + side * 3, ty - 5, 1)
    c.hline(tx + side * 3, tx + side * 5, ty, 1)
    c.set(tx + side * 2, ty + 2, 1)


# ---------------------------------------------------------------------------
# 13 Flipper-Style Senti Scenarios (8-10 fluid frames each)
# ---------------------------------------------------------------------------

def gen_boot_splash() -> List[PixelCanvas]:
    """8f @ 8fps (one-shot): dark sleep -> visor scan -> wink -> wide -> sparks -> salute -> S3."""
    frames: List[PixelCanvas] = []

    # F0: Dark sleep curled low on perch
    f0 = PixelCanvas()
    draw_senti(f0, cx=32, hy=15, eye_mode="sleep", l_wing="tuck", r_wing="tuck", l_ant=(-2, 3, False), r_ant=(2, 3, False), slump=True)
    frames.append(f0)

    # F1: Visor power-on scanline sweep starts
    f1 = PixelCanvas()
    draw_senti(f1, cx=32, hy=14, eye_mode="boot_sweep", eye_sweep=6, l_wing="tuck", r_wing="tuck", l_ant=(-1, 1, False), r_ant=(1, 1, False), slump=True)
    frames.append(f1)

    # F2: Full visor scanline sweep, posture rising
    f2 = PixelCanvas()
    draw_senti(f2, cx=32, hy=13, eye_mode="boot_sweep", eye_sweep=15, l_wing="out", r_wing="out", l_ant=(0, 0, False), r_ant=(0, 0, False))
    frames.append(f2)

    # F3: One eye blinks open (left awake, right blinking)
    f3 = PixelCanvas()
    draw_senti(f3, cx=32, hy=12, eye_mode="wink_r", l_wing="tuck", r_wing="tuck", l_ant=(0, -1, True), r_ant=(0, 0, False))
    frames.append(f3)

    # F4: Both eyes snap wide open
    f4 = PixelCanvas()
    draw_senti(f4, cx=32, hy=12, eye_mode="wide", l_wing="out", r_wing="out", l_ant=(0, -1, True), r_ant=(0, -1, True))
    frames.append(f4)

    # F5: Dual antenna sparks + wings stretching high
    f5 = PixelCanvas()
    draw_senti(f5, cx=32, hy=12, eye_mode="wide", l_wing="up", r_wing="up", l_ant=(-1, -1, True), r_ant=(1, -1, True))
    draw_antenna_spark(f5, 21, 6, -1)
    draw_antenna_spark(f5, 43, 6, 1)
    frames.append(f5)

    # F6: Double salute + corner sparkles
    f6 = PixelCanvas()
    draw_senti(f6, cx=32, hy=12, eye_mode="happy", l_wing="salute", r_wing="salute", l_ant=(0, 0, True), r_ant=(0, 0, True))
    f6.blit_glyph(7, 8, "STAR_BIG")
    f6.blit_glyph(52, 8, "STAR_BIG")
    f6.blit_glyph(11, 30, "STAR_SM")
    f6.blit_glyph(50, 30, "STAR_SM")
    frames.append(f6)

    # F7: Settled S3 sentinel salute
    f7 = PixelCanvas()
    draw_senti(f7, cx=32, hy=12, eye_mode="normal", l_wing="tuck", r_wing="salute", l_ant=(0, 0, True), r_ant=(0, 0, True))
    f7.blit_glyph(48, 5, "S3_S")
    f7.blit_glyph(53, 5, "S3_3")
    f7.blit_glyph(9, 8, "STAR_SM")
    frames.append(f7)
    return frames


def gen_idle_chill() -> List[PixelCanvas]:
    """10f @ 4fps (loop): calm perch -> inhale -> double-blink -> glance L/R -> mini wing bounce -> settle."""
    specs = [
        dict(hy=12, eye="normal", breathe=0, lw="tuck", rw="tuck", l_ant=(0, 0, False), r_ant=(0, 0, False)),
        dict(hy=13, eye="normal", breathe=1, lw="tuck", rw="tuck", l_ant=(0, 0, False), r_ant=(0, 0, False)),
        dict(hy=13, eye="blink", breathe=1, lw="tuck", rw="tuck", l_ant=(0, 0, False), r_ant=(0, 0, False)),
        dict(hy=12, eye="normal", breathe=0, lw="tuck", rw="tuck", l_ant=(0, 0, False), r_ant=(0, 0, False)),
        dict(hy=12, eye="blink", breathe=0, lw="tuck", rw="tuck", l_ant=(0, 0, False), r_ant=(0, 0, False)),
        dict(hy=12, eye="glance_l", breathe=0, lw="tuck", rw="tuck", l_ant=(-2, 1, True), r_ant=(0, 0, False)),
        dict(hy=12, eye="normal", breathe=0, lw="tuck", rw="tuck", l_ant=(0, 0, False), r_ant=(0, 0, False)),
        dict(hy=12, eye="glance_r", breathe=0, lw="tuck", rw="tuck", l_ant=(0, 0, False), r_ant=(2, 1, True)),
        dict(hy=11, eye="happy", breathe=0, lw="out", rw="out", l_ant=(0, -1, True), r_ant=(0, -1, True)),
        dict(hy=13, eye="normal", breathe=1, lw="tuck", rw="tuck", l_ant=(0, 0, False), r_ant=(0, 0, False)),
    ]
    frames: List[PixelCanvas] = []
    for sp in specs:
        c = PixelCanvas()
        draw_senti(
            c,
            cx=32,
            hy=sp["hy"],
            eye_mode=sp["eye"],
            breathe=sp["breathe"],
            l_wing=sp["lw"],
            r_wing=sp["rw"],
            l_ant=sp["l_ant"],
            r_ant=sp["r_ant"],
        )
        frames.append(c)
    return frames


def gen_scan_wifi() -> List[PixelCanvas]:
    """8f @ 8fps (loop): 4-ring expanding Wi-Fi arcs, sweeping eyes, staggered packet dots."""
    frames: List[PixelCanvas] = []
    eye_seq = ["glance_l", "glance_l", "look_up", "look_up", "glance_r", "glance_r", "look_up", "normal"]
    pkt_path = [(52, 11), (49, 9), (46, 8), (43, 7), (40, 7), (37, 8), (35, 9), (33, 9)]
    ring_radii = (3, 6, 9, 12)
    ring_masks = (
        (0,),
        (0, 1),
        (0, 1, 2),
        (0, 1, 2, 3),
        (1, 2, 3),
        (0, 2, 3),
        (0, 1, 3),
        (0, 1, 2),
    )

    for idx in range(8):
        c = PixelCanvas()
        p1 = idx
        p2 = (idx + 4) % 8
        rx_hit = p1 >= 6 or p2 >= 6
        lx_hit = idx in (2, 6)
        draw_senti(
            c,
            cx=22,
            hy=14,
            eye_mode=eye_seq[idx],
            l_wing="tuck",
            r_wing="hold_r",
            l_ant=(0, 0, lx_hit),
            r_ant=(0, 0, rx_hit),
        )
        # Wi-Fi beacon emitter at right (x=50, y=29)
        bx, by = 50, 29
        c.blit_glyph(bx - 1, by - 1, "WIFI_DOT")
        c.vline(bx, by + 2, 43, 1)
        c.hline(bx - 3, bx + 3, 43, 1)

        # 4-ring expanding Wi-Fi arcs radiating up cleanly
        for r_idx in ring_masks[idx]:
            draw_wave_arc(c, bx, by - 2, ring_radii[r_idx], direction="up")

        # Staggered packet dots streaming above arcs into Senti's right antenna
        for p_idx in (p1, p2):
            px, py = pkt_path[p_idx]
            c.rect(px, py, 2, 2, 1, fill=True)
            if p_idx > 0:
                tx, ty = pkt_path[p_idx - 1]
                c.set(tx + 1, ty + 1, 1)
        frames.append(c)
    return frames


def gen_scan_ble() -> List[PixelCanvas]:
    """8f @ 8fps (loop): pulsing diamond BLE rune, 3-stage scan brackets, hopping pips, waving wing."""
    frames: List[PixelCanvas] = []
    wing_seq = ["point_r", "hold_r", "up", "hold_r", "point_r", "hold_r", "up", "hold_r"]
    eye_seq = ["glance_r", "glance_r", "normal", "glance_r", "glance_r", "wide", "glance_r", "normal"]
    bracket_stages = ((1,), (1, 2), (2, 3), (3,), (1,), (1, 2), (2, 3), (3,))
    node_xs = (37, 44, 51, 58)

    for idx in range(8):
        c = PixelCanvas()
        draw_senti(
            c,
            cx=20,
            hy=13,
            eye_mode=eye_seq[idx],
            l_wing="tuck",
            r_wing=wing_seq[idx],
            l_ant=(0, 0, idx in (0, 4)),
            r_ant=(0, 0, idx in (2, 6)),
        )
        # Pulsing diamond around BLE rune centered at (49, 15)
        cx_d, cy_d = 49, 15
        phase = idx % 4
        if phase == 2:
            # Bright solid diamond flash with inverted rune
            for dy in range(-6, 7):
                span = 6 - abs(dy)
                c.hline(cx_d - span, cx_d + span, cy_d + dy, 1)
            c.blit_glyph(47, 11, "BLE_RUNE", val=0)
        else:
            if phase in (1, 3):
                c.line(cx_d, cy_d - 6, cx_d - 6, cy_d, 1)
                c.line(cx_d, cy_d - 6, cx_d + 6, cy_d, 1)
                c.line(cx_d, cy_d + 6, cx_d - 6, cy_d, 1)
                c.line(cx_d, cy_d + 6, cx_d + 6, cy_d, 1)
            elif phase == 0:
                # Corner pulse ticks
                for sx, sy in ((cx_d, cy_d - 6), (cx_d, cy_d + 6), (cx_d - 6, cy_d), (cx_d + 6, cy_d)):
                    c.set(sx, sy, 1)
            c.blit_glyph(47, 11, "BLE_RUNE", val=1)

        # 3-stage concentric scan brackets
        for stage in bracket_stages[idx]:
            if stage == 1:
                c.vline(39, 13, 17, 1)
                c.vline(59, 13, 17, 1)
            elif stage == 2:
                c.vline(37, 11, 19, 1)
                c.vline(61, 11, 19, 1)
            elif stage == 3:
                c.vline(35, 9, 21, 1)
                c.vline(63, 9, 21, 1)

        # Hopping discovery pips at bottom-right
        active_node = idx % 4
        for k, nx in enumerate(node_xs):
            if k == active_node:
                ny = 32 if idx % 2 == 0 else 33
                c.rect(nx, ny, 3, 3, 1, fill=True)
                c.set(nx + 1, ny - 2, 1)
            else:
                c.rect(nx, 37, 2, 2, 1, fill=False)
        frames.append(c)
    return frames


def gen_rf_tx_subghz() -> List[PixelCanvas]:
    """8f @ 10fps (loop): focused > < charge -> twin antenna lightning -> 4-stage waves + spectrum crest."""
    frames: List[PixelCanvas] = []
    # Spectrum bar heights (5 bars between antennas at x=26,29,32,35,38)
    spec_bars = (
        (1, 1, 2, 1, 1),
        (2, 3, 4, 3, 2),
        (3, 5, 4, 5, 3),
        (5, 4, 6, 4, 5),
        (4, 6, 5, 6, 4),
        (6, 5, 7, 5, 6),
        (3, 6, 4, 6, 3),
        (2, 3, 2, 3, 2),
    )
    wave_stages = (
        (),
        (4,),
        (4, 7),
        (4, 7, 10),
        (7, 10, 13),
        (4, 10, 13),
        (4, 7, 13),
        (10,),
    )

    for idx in range(8):
        c = PixelCanvas()
        hy = 13 if idx in (0, 1, 5, 7) else 12
        if idx == 0:
            lw, rw = "tuck", "tuck"
            la, ra = (1, 0, False), (-1, 0, False)
        elif idx == 1:
            lw, rw = "out", "out"
            la, ra = (0, 0, True), (0, 0, True)
        elif idx in (4, 5):
            lw, rw = "up", "up"
            la, ra = (-1, -1, True), (1, -1, True)
        else:
            lw, rw = "out", "out"
            la, ra = (-1, 0, True), (1, 0, True)

        draw_senti(
            c,
            cx=32,
            hy=hy,
            eye_mode="focused",
            l_wing=lw,
            r_wing=rw,
            l_ant=la,
            r_ant=ra,
        )

        # Twin antenna lightning tips during active TX
        if idx in (2, 3, 4, 5):
            l_tx = 22 + la[0]
            r_tx = 42 + ra[0]
            tip_y = hy - 5 + la[1]
            draw_antenna_spark(c, l_tx, tip_y, -1)
            draw_antenna_spark(c, r_tx, tip_y, 1)

        # 4-stage concentric RF carrier waves firing left & right (bounded above raised wings)
        wave_oy = hy - 4
        for r in wave_stages[idx]:
            hh = min(r, 7)
            lx = 19 - r
            c.vline(lx, wave_oy - hh + 1, wave_oy + hh - 1, 1)
            c.set(lx + 1, wave_oy - hh, 1)
            c.set(lx + 1, wave_oy + hh, 1)
            rx = 45 + r
            c.vline(rx, wave_oy - hh + 1, wave_oy + hh - 1, 1)
            c.set(rx - 1, wave_oy - hh, 1)
            c.set(rx - 1, wave_oy + hh, 1)

        # Bouncing center spectrum crest above visor (y=1..7)
        for b_idx, bh in enumerate(spec_bars[idx]):
            bx = 26 + b_idx * 3
            c.rect(bx, 7 - bh, 2, bh, 1, fill=True)
        frames.append(c)
    return frames


def gen_ir_blast() -> List[PixelCanvas]:
    """8f @ 10fps (loop): diode charge glint -> kickback -> laser cone -> triple IR chevrons -> impact."""
    frames: List[PixelCanvas] = []
    for idx in range(8):
        c = PixelCanvas()
        recoil = -1 if idx in (2, 3) else 0
        draw_senti(
            c,
            cx=19 + recoil,
            hy=13,
            eye_mode="focused",
            l_wing="tuck",
            r_wing="hold_r",
            r_ant=(0, 0, idx in (1, 2, 3, 4)),
        )
        # Flipper-style IR blaster held by right wing
        gx, gy = 32 + recoil, 24
        c.rect(gx, gy, 7, 5, 1, fill=True)
        c.set(gx + 1, gy + 1, 0)
        c.set(gx + 1, gy + 3, 0)
        c.rect(gx + 7, gy + 1, 2, 3, 1, fill=True)  # IR LED dome

        tip_x = gx + 10
        cy = gy + 2
        if idx == 0:
            # Subtle diode charge glint
            c.set(tip_x, cy, 1)
            c.set(tip_x - 1, cy - 1, 1)
            c.set(tip_x - 1, cy + 1, 1)
        elif idx == 1:
            # Peak charge glint cross
            c.hline(tip_x - 1, tip_x + 2, cy, 1)
            c.vline(tip_x, cy - 2, cy + 2, 1)
        elif idx == 2:
            # Kickback recoil + sharp laser cone
            c.line(tip_x, cy, 56, cy - 5, 1)
            c.hline(tip_x, 58, cy, 1)
            c.line(tip_x, cy, 56, cy + 5, 1)
        elif idx == 3:
            # Laser cone + first IR pulse chevron
            c.line(tip_x, cy, 58, cy - 6, 1)
            c.hline(tip_x, 59, cy, 1)
            c.line(tip_x, cy, 58, cy + 6, 1)
            draw_chevron_right(c, 45, cy, 2)
        elif idx == 4:
            # Triple expanding IR pulse chevrons
            draw_chevron_right(c, 43, cy, 2)
            draw_chevron_right(c, 49, cy, 4)
            draw_chevron_right(c, 55, cy, 6)
        elif idx == 5:
            # Chevrons advancing + initial target impact dot
            draw_chevron_right(c, 46, cy, 3)
            draw_chevron_right(c, 52, cy, 5)
            draw_chevron_right(c, 58, cy, 7)
            c.blit_glyph(59, cy - 1, "STAR_SM")
        elif idx == 6:
            # Target impact sparkle
            draw_chevron_right(c, 51, cy, 4)
            c.blit_glyph(56, cy - 2, "STAR_BIG")
            c.set(54, cy - 6, 1)
            c.set(54, cy + 6, 1)
        else:
            # Fading target afterglow
            c.blit_glyph(57, cy - 1, "STAR_SM")
            c.set(55, cy - 4, 1)
            c.set(55, cy + 4, 1)
        frames.append(c)
    return frames


def gen_nfc_read() -> List[PixelCanvas]:
    """8f @ 8fps (loop): card slides closer -> 3-stage coupling -> UID flash -> happy wink -> reset."""
    frames: List[PixelCanvas] = []
    kx_seq = (47, 45, 43, 42, 42, 43, 45, 47)
    eye_seq = ("glance_r", "glance_r", "glance_r", "wide", "wide", "happy_wink", "happy", "glance_r")
    wave_stages = (
        (),
        (3,),
        (3, 6),
        (3, 6, 9),
        (6, 9),
        (9,),
        (),
        (),
    )

    for idx in range(8):
        c = PixelCanvas()
        draw_senti(
            c,
            cx=19,
            hy=13,
            eye_mode=eye_seq[idx],
            l_wing="tuck",
            r_wing="hold_r",
            l_ant=(0, 0, idx in (4, 5)),
            r_ant=(0, 0, idx in (2, 3, 4, 5)),
        )
        kx = kx_seq[idx]
        ky = 17
        inv_flash = idx == 4
        c.rrect(kx, ky, 15, 20, val=1, fill=inv_flash)
        fg_card = 0 if inv_flash else 1
        c.rect(kx + 3, ky + 5, 4, 4, fg_card, fill=True)
        c.hline(kx + 3, kx + 11, ky + 13, fg_card)
        c.hline(kx + 3, kx + 9, ky + 16, fg_card)

        # 3-stage inductive coupling waves across gap
        for r in wave_stages[idx]:
            draw_wave_arc(c, 32, 26, r, direction="right")

        # UID read sparkles
        if idx == 4:
            c.blit_glyph(kx + 5, 9, "STAR_SM")
        elif idx == 5:
            c.blit_glyph(kx + 4, 7, "STAR_BIG")
        elif idx == 6:
            c.blit_glyph(kx + 6, 10, "STAR_SM")
        frames.append(c)
    return frames


def gen_usb_hid() -> List[PixelCanvas]:
    """8f @ 10fps (loop): shades glint sweep -> rapid typing -> blinking >_ terminal & rising bits."""
    frames: List[PixelCanvas] = []
    sparks = (
        ((42, 28), (52, 25)),
        ((45, 26), (50, 23)),
        ((48, 24), (54, 27)),
        ((43, 22), (49, 25)),
        ((46, 28), (55, 22)),
        ((41, 25), (51, 27)),
        ((49, 23), (53, 21)),
        ((44, 27), (56, 24)),
    )

    for idx in range(8):
        c = PixelCanvas()
        lw = "type_up" if idx % 2 == 0 else "type_down"
        rw = "type_down" if idx % 2 == 0 else "type_up"
        hy = 13 if idx in (2, 6) else 12
        draw_senti(
            c,
            cx=21,
            hy=hy,
            eye_mode="shades",
            shades_glint=idx,
            l_wing=lw,
            r_wing=rw,
            l_ant=(0, 0, idx in (0, 4)),
            r_ant=(0, 0, idx in (2, 6)),
        )

        # Mini hacker terminal frame at top-right (x=37..59, y=6..19)
        tx, ty = 37, 6
        c.rrect(tx, ty, 23, 14, val=1, fill=False)
        c.hline(tx + 1, tx + 21, ty + 3, 1)
        c.set(tx + 3, ty + 1, 1)
        c.set(tx + 5, ty + 1, 1)
        c.blit_glyph(tx + 3, ty + 6, "PROMPT_GT")
        # Progressive payload strokes + blinking underscore cursor
        typed_len = (idx // 2) * 3
        if typed_len > 0:
            c.hline(tx + 7, tx + 7 + typed_len - 1, ty + 8, 1)
        if idx in (0, 1, 4, 5):
            cx_cur = tx + 7 + typed_len + (1 if typed_len else 0)
            c.hline(cx_cur, min(tx + 20, cx_cur + 3), ty + 10, 1)

        # Crisp tiny keyboard at bottom-right (x=35..59, y=32..41)
        kx, ky = 35, 32
        c.rrect(kx, ky, 25, 10, val=1, fill=False)
        for rx in range(kx + 2, kx + 22, 3):
            c.hline(rx, rx + 1, ky + 2, 1)
            c.hline(rx, rx + 1, ky + 4, 1)
        c.hline(kx + 6, kx + 18, ky + 7, 1)

        # Key press pulse (depressed key + vertical pulse tick)
        active_k = kx + 2 + ((idx * 3) % 18)
        c.set(active_k, ky + 2 + (idx % 2) * 2, 0)
        c.set(active_k, ky - 2, 1)

        # Rising binary sparks between keyboard & terminal
        for sx, sy in sparks[idx]:
            c.rect(sx, sy, 2, 2, 1, fill=(sx % 2 == 0))
        frames.append(c)
    return frames


def gen_gps_search() -> List[PixelCanvas]:
    """8f @ 6fps (loop): smooth parabolic satellite orbit -> dish ping arcs -> downlink beam -> lock."""
    frames: List[PixelCanvas] = []
    sat_positions = (
        (30, 8),
        (34, 5),
        (39, 3),
        (44, 2),
        (49, 4),
        (47, 7),
        (41, 8),
        (35, 9),
    )

    for idx in range(8):
        c = PixelCanvas()
        draw_senti(
            c,
            cx=17,
            hy=14,
            eye_mode="happy" if idx in (6, 7) else "look_up",
            l_wing="tuck",
            r_wing="hold_r",
            l_ant=(0, 0, idx in (6, 7)),
            r_ant=(0, 0, idx in (1, 3, 5, 6)),
        )
        # Parabolic sky dish on tripod at x=29..39, y=26..43
        c.line(31, 35, 34, 43, 1)
        c.line(37, 35, 34, 43, 1)
        c.line(29, 30, 35, 36, 1)
        c.line(30, 29, 36, 35, 1)
        c.line(33, 32, 38, 27, 1)
        c.rect(38, 26, 2, 2, 1, fill=True)

        # Dish ping arcs
        if idx in (0, 1, 2, 7):
            draw_wave_arc(c, 38, 25, 4, direction="diag_ur")
        if idx in (1, 2, 3):
            draw_wave_arc(c, 38, 25, 7, direction="diag_ur")
        if idx in (2, 3):
            draw_wave_arc(c, 38, 25, 10, direction="diag_ur")

        # Smooth parabolic satellite orbit
        sx, sy = sat_positions[idx]
        c.blit_glyph(sx, sy, "SAT_BODY")
        sat_tx, sat_ty = sx + 6, sy + 5

        # Downlink beam connecting satellite to dish feed horn
        if idx == 3:
            c.set(sat_tx, sat_ty + 1, 1)
            c.set((sat_tx + 39) // 2, (sat_ty + 25) // 2, 1)
        elif idx == 4:
            for t in (1, 3, 5):
                bx = sat_tx + (39 - sat_tx) * t // 6
                by = sat_ty + (25 - sat_ty) * t // 6
                c.rect(bx, by, 2, 2, 1, fill=True)
        elif idx == 5:
            c.line(sat_tx, sat_ty, 39, 25, 1)
        elif idx == 6:
            c.blit_glyph(37, 19, "STAR_BIG")
            c.blit_glyph(49, 12, "STAR_SM")
        elif idx == 7:
            c.blit_glyph(38, 19, "STAR_SM")
        frames.append(c)
    return frames


def gen_webui_online() -> List[PixelCanvas]:
    """8f @ 8fps (loop): multi-bar animated equalizer telemetry + bidirectional packets + happy wink."""
    frames: List[PixelCanvas] = []
    eye_seq = ("glance_r", "glance_r", "normal", "glance_r", "glance_r", "happy_wink", "happy", "glance_r")
    eq_heights = (
        (2, 5, 3, 6, 4),
        (4, 7, 5, 4, 6),
        (6, 4, 7, 5, 3),
        (5, 3, 6, 7, 5),
        (3, 6, 4, 5, 7),
        (7, 5, 2, 6, 4),
        (5, 7, 4, 3, 6),
        (3, 4, 6, 5, 2),
    )

    for idx in range(8):
        c = PixelCanvas()
        draw_senti(
            c,
            cx=15,
            hy=13,
            eye_mode=eye_seq[idx],
            l_wing="tuck",
            r_wing="point_r",
            l_ant=(0, 0, idx == 7),
            r_ant=(0, 0, idx in (0, 6, 7)),
        )
        # Browser window (x=34..60, y=9..36)
        wx, wy, ww, wh = 34, 9, 27, 28
        c.rrect(wx, wy, ww, wh, val=1, fill=False)
        c.hline(wx + 1, wx + ww - 2, wy + 5, 1)
        c.set(wx + 3, wy + 2, 1)
        c.set(wx + 6, wy + 2, 1)
        c.set(wx + 9, wy + 2, 1)
        # Activity indicator dot on browser top-right
        if idx in (3, 4):
            c.rect(wx + ww - 5, wy + 2, 2, 2, 1, fill=True)

        # UI header card skeleton
        c.rect(wx + 3, wy + 8, 8, 6, 1, fill=False)
        c.hline(wx + 13, wx + 23, wy + 9, 1)
        c.hline(wx + 13, wx + 20, wy + 12, 1)
        c.hline(wx + 3, wx + 23, wy + 16, 1)

        # 5-bar animated equalizer telemetry
        for b_idx, bh in enumerate(eq_heights[idx]):
            bx = wx + 3 + b_idx * 4 + (1 if b_idx >= 3 else 0)
            c.rect(bx, wy + 25 - bh, 3, bh, 1, fill=True)

        # Bidirectional data packets along antenna-to-browser wire
        c.line(26, 9, 33, 13, 1)
        step = idx if idx < 4 else (7 - idx)
        px = 26 + step * 2
        py = 9 + step
        c.rect(px, py, 2, 2, 1, fill=True)
        frames.append(c)
    return frames


def gen_success_happy() -> List[PixelCanvas]:
    """8f @ 10fps (one-shot): squish -> launch -> soar -> peak heart+stars -> bounce -> wink."""
    frames: List[PixelCanvas] = []

    # F0: Anticipation squish
    f0 = PixelCanvas()
    draw_senti(f0, cx=32, hy=16, eye_mode="happy", l_wing="tuck", r_wing="tuck", l_ant=(0, 1, False), r_ant=(0, 1, False), slump=True)
    frames.append(f0)

    # F1: Upward launch
    f1 = PixelCanvas()
    draw_senti(f1, cx=32, hy=11, eye_mode="happy", l_wing="out", r_wing="out", feet="jump", l_ant=(0, 0, True), r_ant=(0, 0, True))
    frames.append(f1)

    # F2: Soaring flap
    f2 = PixelCanvas()
    draw_senti(f2, cx=32, hy=8, eye_mode="happy", l_wing="up", r_wing="up", feet="jump", l_ant=(0, 0, True), r_ant=(0, 0, True))
    f2.blit_glyph(10, 12, "STAR_SM")
    f2.blit_glyph(51, 12, "STAR_SM")
    frames.append(f2)

    # F3: Peak jump with floating heart + 4 twinkling star bursts (phase A)
    f3 = PixelCanvas()
    draw_senti(f3, cx=32, hy=6, eye_mode="happy", l_wing="up", r_wing="up", feet="jump", l_ant=(-1, 0, True), r_ant=(1, 0, True))
    f3.blit_glyph(30, 0, "HEART")
    f3.blit_glyph(6, 7, "STAR_BIG")
    f3.blit_glyph(53, 7, "STAR_BIG")
    f3.blit_glyph(11, 29, "STAR_SM")
    f3.blit_glyph(50, 29, "STAR_SM")
    frames.append(f3)

    # F4: Peak hang + twinkling stars phase B
    f4 = PixelCanvas()
    draw_senti(f4, cx=32, hy=7, eye_mode="happy", l_wing="salute", r_wing="salute", feet="jump", l_ant=(-1, 0, True), r_ant=(1, 0, True))
    f4.blit_glyph(30, 1, "HEART")
    f4.set(28, 2, 1)
    f4.set(36, 2, 1)
    f4.blit_glyph(7, 8, "STAR_SM")
    f4.blit_glyph(54, 8, "STAR_SM")
    f4.blit_glyph(10, 28, "STAR_BIG")
    f4.blit_glyph(49, 28, "STAR_BIG")
    frames.append(f4)

    # F5: Descent glide
    f5 = PixelCanvas()
    draw_senti(f5, cx=32, hy=10, eye_mode="happy", l_wing="out", r_wing="out", feet="jump", l_ant=(0, 0, True), r_ant=(0, 0, True))
    f5.blit_glyph(12, 10, "STAR_SM")
    f5.blit_glyph(49, 10, "STAR_SM")
    frames.append(f5)

    # F6: Soft landing bounce
    f6 = PixelCanvas()
    draw_senti(f6, cx=32, hy=14, eye_mode="happy", l_wing="salute", r_wing="salute", l_ant=(0, 0, True), r_ant=(0, 0, True), slump=True)
    f6.blit_glyph(14, 7, "STAR_SM")
    f6.blit_glyph(47, 7, "STAR_SM")
    frames.append(f6)

    # F7: Settled cheerful happy wink
    f7 = PixelCanvas()
    draw_senti(f7, cx=32, hy=12, eye_mode="happy_wink", l_wing="tuck", r_wing="salute", l_ant=(0, 0, True), r_ant=(0, 0, True))
    f7.blit_glyph(47, 7, "HEART")
    frames.append(f7)
    return frames


def gen_sleep_lowbat() -> List[PixelCanvas]:
    """8f @ 3fps (loop): 2-stage deep breathing slump -> smooth z->Z->Z diagonal -> blinking critical bat."""
    frames: List[PixelCanvas] = []
    hy_seq = (16, 16, 17, 17, 16, 16, 15, 16)
    breathe_seq = (0, 1, 1, 1, 1, 0, 0, 0)
    z_curve = (
        (36, 20, "Z_TINY"),
        (38, 17, "Z_TINY"),
        (41, 14, "Z_SMALL"),
        (44, 11, "Z_SMALL"),
        (47, 8, "Z_BIG"),
        (50, 5, "Z_BIG"),
        (53, 2, "Z_BIG"),
        None,
    )

    for idx in range(8):
        c = PixelCanvas()
        draw_senti(
            c,
            cx=24,
            hy=hy_seq[idx],
            eye_mode="sleep",
            l_wing="tuck",
            r_wing="tuck",
            l_ant=(-2, 3, False),
            r_ant=(2, 3, False),
            breathe=breathe_seq[idx],
            slump=True,
        )
        # Smooth staggered z -> Z -> Z floating diagonally upward
        for slot in (idx, (idx + 4) % 8):
            item = z_curve[slot]
            if item is not None:
                zx, zy, gname = item
                c.blit_glyph(zx, zy, gname)

        # Blinking critical battery outline at top-left (x=4, y=4)
        c.blit_glyph(4, 4, "BAT_ICON")
        if idx in (0, 1, 4, 5):
            c.rect(6, 5, 2, 4, 1, fill=True)  # critical 1-bar pulse inside shell
        frames.append(c)
    return frames


def gen_alert_error() -> List[PixelCanvas]:
    """8f @ 8fps (one-shot): startled hop -> shake -> shield invert flash -> pulsing ! beacon + strobe."""
    frames: List[PixelCanvas] = []
    cx_seq = (21, 19, 23, 21, 20, 21, 21, 21)
    hy_seq = (9, 13, 13, 13, 13, 13, 13, 13)
    eye_seq = ("wide", "wide", "focused", "wide", "focused", "wide", "focused", "focused")

    for idx in range(8):
        c = PixelCanvas()
        cx_cur = cx_seq[idx]
        hy_cur = hy_seq[idx]
        is_hop = idx == 0
        draw_senti(
            c,
            cx=cx_cur,
            hy=hy_cur,
            eye_mode=eye_seq[idx],
            l_wing="up" if is_hop else "out",
            r_wing="up" if is_hop else "hold_r",
            l_ant=(-1, -1, True),
            r_ant=(1, -1, True),
            feet="jump" if is_hop else "perch",
        )

        # Antenna alert strobe arcs on peak alert frames
        if idx in (1, 3, 5, 6):
            draw_wave_arc(c, cx_cur - 11, hy_cur - 5, 3, direction="left")
            draw_wave_arc(c, cx_cur + 11, hy_cur - 5, 3, direction="right")

        # Sentinel kite shield held forward
        sx = 35 + (cx_cur - 21)
        sy = 24 if is_hop else 22
        inv = idx in (3, 5)
        c.rrect(sx, sy, 13, 15, val=1, fill=inv)
        emblem_val = 0 if inv else 1
        if not inv:
            c.rrect(sx + 2, sy + 2, 9, 11, val=1, fill=False)
        c.rect(sx + 5, sy + 4, 3, 5, emblem_val, fill=True)
        c.rect(sx + 5, sy + 10, 3, 2, emblem_val, fill=True)

        # Pulsing ! warning beacon at upper right
        if idx in (1, 3, 5, 7):
            c.blit_glyph(48, 5, "SHIELD_ALERT")
        else:
            c.blit_glyph(51, 7, "BANG")
            c.rrect(47, 4, 11, 11, val=1, fill=False)
            if idx in (2, 4, 6):
                c.set(45, 2, 1)
                c.set(59, 2, 1)
                c.set(45, 16, 1)
                c.set(59, 16, 1)
        frames.append(c)
    return frames


@dataclass(frozen=True)
class ScenarioSpec:
    id_name: str
    symbol: str
    status_text: str
    fps: int
    default_one_shot: bool
    description: str
    generator: Callable[[], List[PixelCanvas]]


SCENARIOS: Tuple[ScenarioSpec, ...] = (
    ScenarioSpec("BOOT_SPLASH", "boot_splash", "SENTI BOOT", 8, True, "Sleep -> visor scan -> wink -> S3 salute", gen_boot_splash),
    ScenarioSpec("IDLE_CHILL", "idle_chill", "SENTI IDLE", 4, False, "Inhale, double-blink, glance L/R, wing bounce", gen_idle_chill),
    ScenarioSpec("SCAN_WIFI", "scan_wifi", "WIFI SCAN", 8, False, "4-ring Wi-Fi radar, eye sweep & packet stream", gen_scan_wifi),
    ScenarioSpec("SCAN_BLE", "scan_ble", "BLE SCAN", 8, False, "Pulsing diamond BLE rune, 3-stage brackets & pips", gen_scan_ble),
    ScenarioSpec("RF_TX_SUBGHZ", "rf_tx_subghz", "SUBGHZ TX", 10, False, "Focused charge, lightning tips, 4-stage waves & crest", gen_rf_tx_subghz),
    ScenarioSpec("IR_BLAST", "ir_blast", "IR BLAST", 10, False, "Charge glint, recoil, laser cone & IR chevrons", gen_ir_blast),
    ScenarioSpec("NFC_READ", "nfc_read", "NFC READ", 8, False, "Card slide, 3-stage coupling, UID flash & wink", gen_nfc_read),
    ScenarioSpec("USB_HID", "usb_hid", "USB HID", 10, False, "Shades glint sweep, rapid typing & >_ terminal", gen_usb_hid),
    ScenarioSpec("GPS_SEARCH", "gps_search", "GPS SEARCH", 6, False, "Parabolic satellite orbit, dish pings & lock beam", gen_gps_search),
    ScenarioSpec("WEBUI_ONLINE", "webui_online", "WEBUI LIVE", 8, False, "5-bar browser equalizer, bidirectional packets & wink", gen_webui_online),
    ScenarioSpec("SUCCESS_HAPPY", "success_happy", "SUCCESS!", 10, True, "Squish, soar, peak heart + twinkling stars & wink", gen_success_happy),
    ScenarioSpec("SLEEP_LOWBAT", "sleep_lowbat", "LOW BATTERY", 3, False, "2-stage slump, diagonal Zzz & blinking critical bat", gen_sleep_lowbat),
    ScenarioSpec("ALERT_ERROR", "alert_error", "ALERT!", 8, True, "Startled hop, shake, shield invert & ! strobe", gen_alert_error),
)


def draw_pixel_text(img: Image.Image, x: int, y: int, text: str, color: Tuple[int, int, int], scale: int = 2) -> None:
    """Draw crisp scaled 3x5 bitmap text onto an RGB PIL image."""
    px = img.load()
    w, h = img.size
    cx = x
    for ch in text.upper():
        glyph = FONT_3X5.get(ch, FONT_3X5[" "])
        for gy, row in enumerate(glyph):
            for gx, bit in enumerate(row):
                if bit == "#":
                    for sy in range(scale):
                        for sx in range(scale):
                            px_x = cx + gx * scale + sx
                            px_y = y + gy * scale + sy
                            if 0 <= px_x < w and 0 <= px_y < h:
                                px[px_x, px_y] = color
        cx += 4 * scale


def render_canvas_rgb(canvas: PixelCanvas, scale: int, fg: Tuple[int, int, int], bg: Tuple[int, int, int]) -> Image.Image:
    im = Image.new("RGB", (canvas.width * scale, canvas.height * scale), bg)
    px = im.load()
    for y in range(canvas.height):
        for x in range(canvas.width):
            col = fg if canvas.buf[y][x] else bg
            if col != bg:
                for sy in range(scale):
                    for sx in range(scale):
                        px[x * scale + sx, y * scale + sy] = col
    return im


def generate_header(all_frames: Dict[str, List[Tuple[PixelCanvas, bytes]]], out_path: pathlib.Path) -> None:
    lines: List[str] = []
    lines.append("#pragma once")
    lines.append("")
    lines.append("// AUTO-GENERATED by custom-firmware/tools/generate_mascot_assets.py")
    lines.append("// Senti (Sentinel Cyber-Owl) 64x48 1-bit U8g2 XBM PROGMEM frames (LSB-first per byte)")
    lines.append("")
    lines.append("#include <cstddef>")
    lines.append("#include <cstdint>")
    lines.append("")
    lines.append("#if defined(UNIT_TEST) || !defined(ARDUINO)")
    lines.append("#  ifndef PROGMEM")
    lines.append("#    define PROGMEM")
    lines.append("#  endif")
    lines.append("#else")
    lines.append("#  include <Arduino.h>")
    lines.append("#  include <pgmspace.h>")
    lines.append("#endif")
    lines.append("")
    lines.append("inline constexpr uint16_t MASCOT_WIDTH = 64;")
    lines.append("inline constexpr uint16_t MASCOT_HEIGHT = 48;")
    lines.append("inline constexpr size_t MASCOT_FRAME_BYTES = (MASCOT_WIDTH / 8) * MASCOT_HEIGHT;  // 384")
    lines.append("")
    lines.append("enum class MascotScenario : uint8_t {")
    for idx, spec in enumerate(SCENARIOS):
        lines.append(f"    {spec.id_name} = {idx},")
    lines.append(f"    COUNT = {len(SCENARIOS)}")
    lines.append("};")
    lines.append("")
    lines.append("inline constexpr size_t MASCOT_SCENARIO_COUNT = static_cast<size_t>(MascotScenario::COUNT);")
    lines.append("")
    lines.append("struct MascotScenarioMeta {")
    lines.append("    MascotScenario id;")
    lines.append("    const char* name;")
    lines.append("    const char* statusText;")
    lines.append("    uint16_t width;")
    lines.append("    uint16_t height;")
    lines.append("    uint8_t frameCount;")
    lines.append("    uint8_t fps;")
    lines.append("    bool defaultOneShot;")
    lines.append("    const uint8_t* const* frames;")
    lines.append("};")
    lines.append("")

    total_bytes = 0
    for spec in SCENARIOS:
        frames = all_frames[spec.id_name]
        for f_idx, (_canvas, xbm) in enumerate(frames):
            total_bytes += len(xbm)
            arr_name = f"kMascot_{spec.symbol}_f{f_idx}"
            lines.append(f"alignas(4) inline const uint8_t {arr_name}[MASCOT_FRAME_BYTES] PROGMEM = {{")
            for row_start in range(0, len(xbm), 16):
                chunk = ", ".join(f"0x{b:02X}" for b in xbm[row_start : row_start + 16])
                comma = "," if row_start + 16 < len(xbm) else ""
                lines.append(f"    {chunk}{comma}")
            lines.append("};")
        ptr_list = ", ".join(f"kMascot_{spec.symbol}_f{i}" for i in range(len(frames)))
        lines.append(f"inline const uint8_t* const kMascot_{spec.symbol}_frames[{len(frames)}] PROGMEM = {{ {ptr_list} }};")
        lines.append("")

    lines.append(f"// Total bitmap Flash footprint: {total_bytes} bytes ({total_bytes / 1024.0:.2f} KiB)")
    lines.append("inline constexpr MascotScenarioMeta kMascotScenarios[MASCOT_SCENARIO_COUNT] = {")
    for spec in SCENARIOS:
        f_count = len(all_frames[spec.id_name])
        oneshot = "true" if spec.default_one_shot else "false"
        lines.append(
            f'    {{MascotScenario::{spec.id_name}, "{spec.id_name}", "{spec.status_text}", '
            f"MASCOT_WIDTH, MASCOT_HEIGHT, {f_count}, {spec.fps}, {oneshot}, kMascot_{spec.symbol}_frames}},"
        )
    lines.append("};")
    lines.append("")
    lines.append("inline const MascotScenarioMeta& getMascotScenarioMeta(MascotScenario sc) {")
    lines.append("    const size_t idx = static_cast<size_t>(sc);")
    lines.append("    if (idx >= MASCOT_SCENARIO_COUNT) {")
    lines.append("        return kMascotScenarios[static_cast<size_t>(MascotScenario::IDLE_CHILL)];")
    lines.append("    }")
    lines.append("    return kMascotScenarios[idx];")
    lines.append("}")
    lines.append("")

    out_path.parent.mkdir(parents=True, exist_ok=True)
    out_path.write_text("\n".join(lines), encoding="utf-8")


def generate_storyboard(all_frames: Dict[str, List[Tuple[PixelCanvas, bytes]]], out_paths: Iterable[pathlib.Path]) -> None:
    scale = 3
    cell_w = WIDTH * scale    # 192
    cell_h = HEIGHT * scale   # 144
    max_cols = max(len(v) for v in all_frames.values())
    label_w = 248
    pad_x = 12
    pad_y = 14
    header_h = 66

    board_w = label_w + max_cols * (cell_w + pad_x) + 16
    board_h = header_h + len(SCENARIOS) * (cell_h + pad_y) + 16

    bg_outer = (10, 14, 22)
    bg_screen = (6, 10, 16)
    border_screen = (38, 58, 84)
    fg_oled = (210, 248, 255)
    fg_accent = (0, 224, 184)
    fg_amber = (255, 178, 56)
    fg_muted = (130, 152, 180)

    sheet = Image.new("RGB", (board_w, board_h), bg_outer)
    draw = ImageDraw.Draw(sheet)

    total_frames = sum(len(v) for v in all_frames.values())
    draw_pixel_text(sheet, 18, 14, f"SENTI 64X48 CYBER-OWL STORYBOARD ({len(SCENARIOS)} SCENARIOS / {total_frames} FRAMES)", fg_accent, scale=2)
    draw_pixel_text(sheet, 18, 32, "SENTINEL-S3 PROGMEM U8G2 XBM (384 B/FRAME)", fg_muted, scale=2)

    for col in range(max_cols):
        cx = label_w + col * (cell_w + pad_x) + cell_w // 2 - 8
        draw_pixel_text(sheet, cx, header_h - 16, f"F{col}", fg_muted, scale=2)

    for row_idx, spec in enumerate(SCENARIOS):
        ry = header_h + row_idx * (cell_h + pad_y)
        frames = all_frames[spec.id_name]
        mode_tag = "1SHOT" if spec.default_one_shot else "LOOP"

        # Row label block
        draw.rectangle([12, ry, label_w - 14, ry + cell_h], fill=(16, 23, 34), outline=(32, 46, 68))
        draw_pixel_text(sheet, 20, ry + 14, spec.id_name, fg_oled, scale=2)
        draw_pixel_text(sheet, 20, ry + 34, f"{len(frames)}F @ {spec.fps}FPS [{mode_tag}]", fg_amber if spec.default_one_shot else fg_accent, scale=2)
        draw_pixel_text(sheet, 20, ry + 54, f"HUD: {spec.status_text}", fg_muted, scale=2)

        for col_idx, (canvas, _xbm) in enumerate(frames):
            fx = label_w + col_idx * (cell_w + pad_x)
            draw.rectangle([fx - 2, ry - 2, fx + cell_w + 1, ry + cell_h + 1], fill=bg_screen, outline=border_screen, width=2)
            tile = render_canvas_rgb(canvas, scale=scale, fg=fg_oled, bg=bg_screen)
            sheet.paste(tile, (fx, ry))

    for out_path in out_paths:
        out_path.parent.mkdir(parents=True, exist_ok=True)
        sheet.save(out_path, format="PNG")


def generate_gif(all_frames: Dict[str, List[Tuple[PixelCanvas, bytes]]], out_paths: Iterable[pathlib.Path]) -> None:
    scale = 4
    hud_top = 26
    hud_bot = 22
    w = WIDTH * scale
    h = hud_top + HEIGHT * scale + hud_bot

    bg = (7, 11, 18)
    fg = (212, 248, 255)
    accent = (0, 224, 184)

    gif_frames: List[Image.Image] = []
    durations: List[int] = []

    for spec in SCENARIOS:
        frames = all_frames[spec.id_name]
        frame_ms = max(60, int(round(1000.0 / spec.fps)))
        # Play ~1.4s minimum per scenario so every pose is clearly visible
        repeats = 1 if spec.default_one_shot else max(2, int(round((1400.0 / frame_ms) / len(frames))))
        total_cycles = repeats if not spec.default_one_shot else 2

        for _cycle in range(total_cycles):
            for canvas, _xbm in frames:
                frame_img = Image.new("RGB", (w, h), bg)
                draw = ImageDraw.Draw(frame_img)
                draw.rectangle([0, 0, w - 1, hud_top - 2], fill=(14, 22, 34))
                draw.line([0, hud_top - 2, w - 1, hud_top - 2], fill=(38, 58, 84))
                draw.rectangle([0, h - hud_bot + 1, w - 1, h - 1], fill=(14, 22, 34))
                draw.line([0, h - hud_bot + 1, w - 1, h - hud_bot + 1], fill=(38, 58, 84))

                draw_pixel_text(frame_img, 8, 8, spec.id_name, accent, scale=2)

                sprite = render_canvas_rgb(canvas, scale=scale, fg=fg, bg=bg)
                frame_img.paste(sprite, (0, hud_top))

                draw_pixel_text(frame_img, 8, h - hud_bot + 7, spec.status_text, fg, scale=2)

                gif_frames.append(frame_img.convert("P", palette=Image.Palette.ADAPTIVE, colors=32))
                durations.append(frame_ms)

    for out_path in out_paths:
        out_path.parent.mkdir(parents=True, exist_ok=True)
        gif_frames[0].save(
            out_path,
            save_all=True,
            append_images=gif_frames[1:],
            duration=durations,
            loop=0,
            optimize=False,
        )


def main() -> int:
    default_root = pathlib.Path(__file__).resolve().parent.parent
    parser = argparse.ArgumentParser(description="Generate Senti 64x48 PROGMEM XBM mascot assets and previews.")
    parser.add_argument(
        "--header",
        type=pathlib.Path,
        default=default_root / "include" / "ui" / "mascot_assets.h",
        help="Output path for generated mascot_assets.h",
    )
    parser.add_argument(
        "--preview-dir",
        type=pathlib.Path,
        action="append",
        default=[],
        help="Directory to write senti_storyboard.png and senti_animations.gif (repeatable).",
    )
    args = parser.parse_args()

    all_frames: Dict[str, List[Tuple[PixelCanvas, bytes]]] = {}
    total_frames = 0
    for spec in SCENARIOS:
        canvases = spec.generator()
        encoded: List[Tuple[PixelCanvas, bytes]] = []
        for idx, c in enumerate(canvases):
            xbm = c.to_xbm_bytes()
            decoded = PixelCanvas.from_xbm_bytes(xbm)
            if decoded.buf != c.buf:
                raise RuntimeError(f"XBM roundtrip mismatch in {spec.id_name} frame {idx}")
            encoded.append((c, xbm))
            total_frames += 1
        all_frames[spec.id_name] = encoded

    generate_header(all_frames, args.header)
    print(f"Generated {args.header} ({len(SCENARIOS)} scenarios, {total_frames} frames, {total_frames * FRAME_BYTES} bytes PROGMEM)")

    if args.preview_dir:
        png_paths = [d / "senti_storyboard.png" for d in args.preview_dir]
        gif_paths = [d / "senti_animations.gif" for d in args.preview_dir]
        generate_storyboard(all_frames, png_paths)
        generate_gif(all_frames, gif_paths)
        for p in png_paths + gif_paths:
            print(f"Wrote preview: {p}")

    return 0


if __name__ == "__main__":
    sys.exit(main())
