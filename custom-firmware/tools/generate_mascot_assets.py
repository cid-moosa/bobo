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
    "MOON": (
        "..####.",
        ".###...",
        "###....",
        "###....",
        ".###...",
        "..####.",
    ),
    "GEAR_3X3": (
        ".#.",
        "#.#",
        ".#.",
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
    "LOCK_PAD": (
        ".###.",
        "#...#",
        "#####",
        "##.##",
        "#####",
    ),
    "FOLDER_ICON": (
        ".###.....",
        "########.",
        "#.......#",
        "#..###..#",
        "#.......#",
        "#########",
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
    elif l_wing == "point_l":
        c.hline(cx - 14, cx - 8, wy + 2, 1)
        c.hline(cx - 14, cx - 9, wy + 3, 1)
        c.set(cx - 13, wy + 4, 1)
    elif l_wing == "hold_l":
        c.line(cx - 8, wy + 2, cx - 13, wy + 1, 1)
        c.line(cx - 8, wy + 4, cx - 13, wy + 3, 1)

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
    elif eye_mode == "dash":
        # Cool forward-facing > > speed optics
        for ox in (cx - 6, cx + 2):
            c.line(ox, ey + 1, ox + 3, ey + 2, 1)
            c.line(ox, ey + 3, ox + 3, ey + 2, 1)
            c.set(ox + 4, ey + 2, 1)
    elif eye_mode == "dash_l":
        # Cool leftward < < speed optics
        for ox in (cx - 2, cx + 6):
            c.line(ox, ey + 1, ox - 3, ey + 2, 1)
            c.line(ox, ey + 3, ox - 3, ey + 2, 1)
            c.set(ox - 4, ey + 2, 1)
    elif eye_mode == "drowsy":
        # Heavy half-lidded sleepy eyes before full sleep
        for ex in (cx - 7, cx + 2):
            c.hline(ex, ex + 5, ey + 2, 1)
            c.rect(ex + 1, ey + 3, 4, 2, 1, fill=True)
            c.set(ex + 2, ey + 3, 0)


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


def draw_chevron_left(c: PixelCanvas, tip_x: int, cy: int, half_h: int) -> None:
    """Draw a crisp 1px-thick left-pointing '<' chevron centered at (tip_x, cy)."""
    for dy in range(-half_h, half_h + 1):
        c.set(tip_x + abs(dy), cy + dy, 1)


def draw_ring(c: PixelCanvas, cx: int, cy: int, r: int) -> None:
    """Draw an integer-rasterized pixel pulse ring centered at (cx, cy)."""
    if r <= 0:
        return
    x = r
    y = 0
    err = 1 - r
    while x >= y:
        for px, py in (
            (cx + x, cy + y), (cx + y, cy + x),
            (cx - y, cy + x), (cx - x, cy + y),
            (cx - x, cy - y), (cx - y, cy - x),
            (cx + y, cy - x), (cx + x, cy - y),
        ):
            c.set(px, py, 1)
        y += 1
        if err < 0:
            err += 2 * y + 1
        else:
            x -= 1
            err += 2 * (y - x) + 1


def draw_gear(c: PixelCanvas, cx: int, cy: int, r: int, phase: int) -> None:
    """Draw an 8-tooth rotating mechanical cyber gear centered at (cx, cy)."""
    draw_ring(c, cx, cy, r - 1)
    draw_ring(c, cx, cy, max(2, r // 2 - 1))
    c.rect(cx - 1, cy - 1, 2, 2, 1, fill=True)
    # Cardinal vs diagonal teeth alternate by phase % 2
    diag = (phase % 2) == 1
    if not diag:
        c.rect(cx - 1, cy - r - 2, 2, 2, 1, fill=True)
        c.rect(cx - 1, cy + r + 1, 2, 2, 1, fill=True)
        c.rect(cx - r - 2, cy - 1, 2, 2, 1, fill=True)
        c.rect(cx + r + 1, cy - 1, 2, 2, 1, fill=True)
        d = max(2, (r * 7) // 10)
        for sx, sy in ((-1, -1), (1, -1), (-1, 1), (1, 1)):
            c.set(cx + sx * d, cy + sy * d, 1)
            c.set(cx + sx * (d + 1), cy + sy * (d + 1), 1)
    else:
        d = max(2, (r * 7) // 10) + 1
        for sx, sy in ((-1, -1), (1, -1), (-1, 1), (1, 1)):
            c.rect(cx + sx * d - 1, cy + sy * d - 1, 2, 2, 1, fill=True)
        for ox, oy in ((0, -r), (0, r), (-r, 0), (r, 0)):
            c.set(cx + ox, cy + oy, 1)


def draw_speed_streaks(c: PixelCanvas, x_start: int, y_mid: int, direction: int, phase: int) -> None:
    """Draw trailing cyber motion streaks behind a leaping Senti."""
    for idx, dy in enumerate((-6, 0, 6)):
        length = 5 + ((idx + phase) % 3) * 3
        x0 = x_start
        x1 = x_start + direction * length
        c.hline(x0, x1, y_mid + dy, 1)
        c.set(x1 + direction * 2, y_mid + dy, 1)


# ---------------------------------------------------------------------------
# 22 Flipper-Style Senti Scenarios (~234 fluid frames across 1-bit OLED)
# ---------------------------------------------------------------------------

def gen_boot_splash() -> List[PixelCanvas]:
    """12f @ 10fps (one-shot): dark sleep -> perch surge -> laser sweep -> wink -> surge -> S3 salute."""
    frames: List[PixelCanvas] = []

    # F0: Deep dark slumber on rail
    f0 = PixelCanvas()
    draw_senti(f0, cx=32, hy=16, eye_mode="sleep", l_wing="tuck", r_wing="tuck", l_ant=(-2, 3, False), r_ant=(2, 3, False), slump=True)
    frames.append(f0)

    # F1: Perch power-on energy ripple converging inward
    f1 = PixelCanvas()
    draw_senti(f1, cx=32, hy=15, eye_mode="sleep", l_wing="tuck", r_wing="tuck", l_ant=(-1, 2, False), r_ant=(1, 2, False), slump=True)
    f1.hline(8, 22, 42, 1)
    f1.hline(42, 56, 42, 1)
    frames.append(f1)

    # F2: Visor laser sweep initiates
    f2 = PixelCanvas()
    draw_senti(f2, cx=32, hy=14, eye_mode="boot_sweep", eye_sweep=5, l_wing="tuck", r_wing="tuck", l_ant=(-1, 1, False), r_ant=(1, 1, False), slump=True)
    frames.append(f2)

    # F3: Visor laser sweep mid
    f3 = PixelCanvas()
    draw_senti(f3, cx=32, hy=13, eye_mode="boot_sweep", eye_sweep=11, l_wing="out", r_wing="out", l_ant=(0, 0, False), r_ant=(0, 0, False))
    frames.append(f3)

    # F4: Full visor lock sweep
    f4 = PixelCanvas()
    draw_senti(f4, cx=32, hy=13, eye_mode="boot_sweep", eye_sweep=15, l_wing="out", r_wing="out", l_ant=(0, 0, True), r_ant=(0, 0, True))
    frames.append(f4)

    # F5: Left optic boots up first with wink
    f5 = PixelCanvas()
    draw_senti(f5, cx=32, hy=12, eye_mode="wink_r", l_wing="tuck", r_wing="tuck", l_ant=(0, -1, True), r_ant=(0, 0, False))
    frames.append(f5)

    # F6: Both eyes snap wide awake
    f6 = PixelCanvas()
    draw_senti(f6, cx=32, hy=12, eye_mode="wide", l_wing="out", r_wing="out", l_ant=(0, -1, True), r_ant=(0, -1, True))
    frames.append(f6)

    # F7: Wings thrust upward with twin antenna arcs
    f7 = PixelCanvas()
    draw_senti(f7, cx=32, hy=10, eye_mode="wide", l_wing="up", r_wing="up", l_ant=(-1, -1, True), r_ant=(1, -1, True), feet="jump")
    draw_antenna_spark(f7, 21, 4, -1)
    draw_antenna_spark(f7, 43, 4, 1)
    frames.append(f7)

    # F8: Radial Sentinel halo shockwave phase 1
    f8 = PixelCanvas()
    draw_senti(f8, cx=32, hy=11, eye_mode="happy", l_wing="salute", r_wing="salute", l_ant=(0, 0, True), r_ant=(0, 0, True))
    draw_ring(f8, 32, 24, 17)
    frames.append(f8)

    # F9: Expanding Sentinel halo + twin corner stars
    f9 = PixelCanvas()
    draw_senti(f9, cx=32, hy=12, eye_mode="happy", l_wing="salute", r_wing="salute", l_ant=(0, 0, True), r_ant=(0, 0, True))
    draw_ring(f9, 32, 24, 22)
    f9.blit_glyph(7, 8, "STAR_BIG")
    f9.blit_glyph(52, 8, "STAR_BIG")
    frames.append(f9)

    # F10: S3 crest appears + happy salute
    f10 = PixelCanvas()
    draw_senti(f10, cx=32, hy=12, eye_mode="normal", l_wing="tuck", r_wing="salute", l_ant=(0, 0, True), r_ant=(0, 0, True))
    f10.blit_glyph(48, 5, "S3_S")
    f10.blit_glyph(53, 5, "S3_3")
    f10.blit_glyph(9, 8, "STAR_BIG")
    f10.blit_glyph(51, 31, "STAR_SM")
    frames.append(f10)

    # F11: Settled cheeky Senti welcome wink
    f11 = PixelCanvas()
    draw_senti(f11, cx=32, hy=12, eye_mode="happy_wink", l_wing="tuck", r_wing="salute", l_ant=(0, 0, True), r_ant=(0, 0, True))
    f11.blit_glyph(48, 5, "S3_S")
    f11.blit_glyph(53, 5, "S3_3")
    f11.blit_glyph(10, 9, "STAR_SM")
    frames.append(f11)
    return frames


def gen_idle_chill() -> List[PixelCanvas]:
    """14f @ 5fps (loop): calm inhale -> double blink -> curious look L/R -> playful hop -> happy wink."""
    specs = [
        dict(hy=12, eye="normal", breathe=0, lw="tuck", rw="tuck", la=(0, 0, False), ra=(0, 0, False), feet="perch", spark=(8, 18)),
        dict(hy=13, eye="normal", breathe=1, lw="tuck", rw="tuck", la=(0, 0, False), ra=(0, 0, False), feet="perch", spark=(9, 15)),
        dict(hy=13, eye="blink", breathe=1, lw="tuck", rw="tuck", la=(0, 0, False), ra=(0, 0, False), feet="perch", spark=(11, 13)),
        dict(hy=12, eye="normal", breathe=0, lw="tuck", rw="tuck", la=(0, 0, False), ra=(0, 0, False), feet="perch", spark=None),
        dict(hy=12, eye="blink", breathe=0, lw="tuck", rw="tuck", la=(0, 0, False), ra=(0, 0, False), feet="perch", spark=None),
        dict(hy=12, eye="glance_l", breathe=0, lw="out", rw="tuck", la=(-2, 1, True), ra=(0, 0, False), feet="perch", spark=(12, 9)),
        dict(hy=12, eye="glance_l", breathe=0, lw="tuck", rw="tuck", la=(-1, 0, True), ra=(0, 0, False), feet="perch", spark=(10, 8)),
        dict(hy=12, eye="normal", breathe=0, lw="tuck", rw="tuck", la=(0, 0, False), ra=(0, 0, False), feet="perch", spark=None),
        dict(hy=12, eye="glance_r", breathe=0, lw="tuck", rw="out", la=(0, 0, False), ra=(2, 1, True), feet="perch", spark=(51, 9)),
        dict(hy=12, eye="glance_r", breathe=0, lw="tuck", rw="tuck", la=(0, 0, False), ra=(1, 0, True), feet="perch", spark=(53, 7)),
        dict(hy=14, eye="happy", breathe=1, lw="tuck", rw="tuck", la=(0, 1, False), ra=(0, 1, False), feet="perch", spark=None),
        dict(hy=9, eye="happy", breathe=0, lw="up", rw="up", la=(0, -1, True), ra=(0, -1, True), feet="jump", spark=(54, 15)),
        dict(hy=12, eye="happy_wink", breathe=0, lw="tuck", rw="salute", la=(0, 0, True), ra=(0, 0, True), feet="perch", spark=(50, 11)),
        dict(hy=13, eye="normal", breathe=1, lw="tuck", rw="tuck", la=(0, 0, False), ra=(0, 0, False), feet="perch", spark=(55, 19)),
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
            l_ant=sp["la"],
            r_ant=sp["ra"],
            feet=sp["feet"],
        )
        if sp["spark"] is not None:
            sx, sy = sp["spark"]
            c.set(sx, sy, 1)
            c.set(sx + 1, sy - 1, 1)
        frames.append(c)
    return frames


def gen_sleep() -> List[PixelCanvas]:
    """12f @ 4fps (loop): drowsy slump -> deep cozy breathing -> moonlit stars & diagonal Zzz."""
    frames: List[PixelCanvas] = []
    hy_seq = (15, 16, 16, 17, 17, 17, 16, 16, 15, 16, 16, 17)
    breathe_seq = (0, 0, 1, 1, 1, 1, 1, 0, 0, 0, 1, 1)
    z_curve = (
        (35, 22, "Z_TINY"),
        (37, 19, "Z_TINY"),
        (40, 16, "Z_SMALL"),
        (43, 13, "Z_SMALL"),
        (46, 10, "Z_BIG"),
        (49, 7, "Z_BIG"),
        (52, 4, "Z_BIG"),
        (55, 1, "Z_TINY"),
        None, None, None, None,
    )
    stars = ((15, 6), (25, 4), (42, 6), (57, 14), (11, 15))

    for idx in range(12):
        c = PixelCanvas()
        eye_mode = "drowsy" if idx == 0 else "sleep"
        draw_senti(
            c,
            cx=23,
            hy=hy_seq[idx],
            eye_mode=eye_mode,
            l_wing="tuck",
            r_wing="tuck",
            l_ant=(-2, 3, False),
            r_ant=(2, 3, False),
            breathe=breathe_seq[idx],
            slump=True,
        )
        # Crescent moon at top-left (no battery icon!)
        c.blit_glyph(4, 3, "MOON")
        # Gentle twinkling night stars
        for s_idx, (sx, sy) in enumerate(stars):
            if (idx + s_idx) % 4 == 0:
                c.blit_glyph(sx - 1, sy - 1, "STAR_SM")
            elif (idx + s_idx) % 2 == 0:
                c.set(sx, sy, 1)
        # Dual staggered floating Zzz streams
        for slot in (idx, (idx + 6) % 12):
            item = z_curve[slot]
            if item is not None:
                c.blit_glyph(item[0], item[1], item[2])
        frames.append(c)
    return frames


def gen_menu_hop_next() -> List[PixelCanvas]:
    """6f @ 16fps (one-shot): energetic rightward cyber-owl hop when scrolling Next/CW."""
    frames: List[PixelCanvas] = []
    poses = [
        dict(cx=17, hy=16, eye="dash", lw="tuck", rw="tuck", feet="perch", slump=True, streak=(7, 30)),
        dict(cx=24, hy=10, eye="dash", lw="out", rw="up", feet="jump", slump=False, streak=(6, 26)),
        dict(cx=34, hy=7, eye="dash", lw="tuck", rw="tuck", feet="jump", slump=False, streak=(14, 24)),
        dict(cx=44, hy=10, eye="dash", lw="up", rw="out", feet="jump", slump=False, streak=(24, 26)),
        dict(cx=36, hy=15, eye="focused", lw="out", rw="out", feet="perch", slump=True, streak=None),
        dict(cx=32, hy=12, eye="glance_r", lw="tuck", rw="point_r", feet="perch", slump=False, streak=None),
    ]
    for idx, p in enumerate(poses):
        c = PixelCanvas()
        draw_senti(
            c,
            cx=p["cx"],
            hy=p["hy"],
            eye_mode=p["eye"],
            l_wing=p["lw"],
            r_wing=p["rw"],
            l_ant=(-1 if idx in (1, 2) else 0, 0, idx >= 2),
            r_ant=(1 if idx >= 2 else 0, -1 if idx in (2, 3) else 0, True),
            feet=p["feet"],
            slump=p["slump"],
        )
        if p["streak"] is not None:
            draw_speed_streaks(c, p["streak"][0], p["streak"][1], -1, idx)
        if idx in (2, 3):
            draw_chevron_right(c, 58, 22, 3)
        if idx == 5:
            c.blit_glyph(51, 18, "STAR_SM")
        frames.append(c)
    return frames


def gen_menu_hop_prev() -> List[PixelCanvas]:
    """6f @ 16fps (one-shot): energetic leftward cyber-owl hop when scrolling Prev/CCW."""
    frames: List[PixelCanvas] = []
    poses = [
        dict(cx=47, hy=16, eye="dash_l", lw="tuck", rw="tuck", feet="perch", slump=True, streak=(56, 30)),
        dict(cx=40, hy=10, eye="dash_l", lw="up", rw="out", feet="jump", slump=False, streak=(57, 26)),
        dict(cx=30, hy=7, eye="dash_l", lw="tuck", rw="tuck", feet="jump", slump=False, streak=(50, 24)),
        dict(cx=20, hy=10, eye="dash_l", lw="out", rw="up", feet="jump", slump=False, streak=(40, 26)),
        dict(cx=28, hy=15, eye="focused", lw="out", rw="out", feet="perch", slump=True, streak=None),
        dict(cx=32, hy=12, eye="glance_l", lw="point_l", rw="tuck", feet="perch", slump=False, streak=None),
    ]
    for idx, p in enumerate(poses):
        c = PixelCanvas()
        draw_senti(
            c,
            cx=p["cx"],
            hy=p["hy"],
            eye_mode=p["eye"],
            l_wing=p["lw"],
            r_wing=p["rw"],
            l_ant=(-1 if idx >= 2 else 0, -1 if idx in (2, 3) else 0, True),
            r_ant=(1 if idx in (1, 2) else 0, 0, idx >= 2),
            feet=p["feet"],
            slump=p["slump"],
        )
        if p["streak"] is not None:
            draw_speed_streaks(c, p["streak"][0], p["streak"][1], 1, idx)
        if idx in (2, 3):
            draw_chevron_left(c, 5, 22, 3)
        if idx == 5:
            c.blit_glyph(10, 18, "STAR_SM")
        frames.append(c)
    return frames


def gen_option_select() -> List[PixelCanvas]:
    """6f @ 16fps (one-shot): focus lock -> radial cyber burst -> salute confirmation."""
    frames: List[PixelCanvas] = []
    for idx in range(6):
        c = PixelCanvas()
        if idx == 0:
            draw_senti(c, cx=32, hy=15, eye_mode="focused", l_wing="tuck", r_wing="tuck", slump=True, l_ant=(0, 0, True), r_ant=(0, 0, True))
        elif idx == 1:
            draw_senti(c, cx=32, hy=11, eye_mode="wide", l_wing="out", r_wing="out", feet="jump", l_ant=(0, -1, True), r_ant=(0, -1, True))
            draw_ring(c, 32, 23, 13)
        elif idx == 2:
            draw_senti(c, cx=32, hy=9, eye_mode="happy", l_wing="up", r_wing="up", feet="jump", l_ant=(-1, -1, True), r_ant=(1, -1, True))
            draw_ring(c, 32, 23, 18)
            draw_antenna_spark(c, 21, 3, -1)
            draw_antenna_spark(c, 43, 3, 1)
        elif idx == 3:
            draw_senti(c, cx=32, hy=11, eye_mode="happy", l_wing="salute", r_wing="salute", l_ant=(0, 0, True), r_ant=(0, 0, True))
            draw_ring(c, 32, 23, 22)
            c.blit_glyph(7, 8, "STAR_BIG")
            c.blit_glyph(52, 8, "STAR_BIG")
        elif idx == 4:
            draw_senti(c, cx=32, hy=13, eye_mode="happy_wink", l_wing="tuck", r_wing="salute", l_ant=(0, 0, True), r_ant=(0, 0, True))
            c.blit_glyph(9, 10, "STAR_SM")
            c.blit_glyph(51, 10, "STAR_SM")
        else:
            draw_senti(c, cx=32, hy=12, eye_mode="normal", l_wing="tuck", r_wing="salute", l_ant=(0, 0, True), r_ant=(0, 0, True))
        frames.append(c)
    return frames


def gen_menu_back() -> List[PixelCanvas]:
    """10f @ 10fps (loop): Senti pointing toward an animated left-exit portal with scrolling << chevrons."""
    frames: List[PixelCanvas] = []
    for idx in range(10):
        c = PixelCanvas()
        draw_senti(
            c,
            cx=43,
            hy=13,
            eye_mode="happy_wink" if idx in (4, 5) else "glance_l",
            l_wing="point_l",
            r_wing="tuck",
            l_ant=(-1, 0, idx % 2 == 0),
            r_ant=(0, 0, idx in (2, 7)),
        )
        # Left exit portal frame at x=3..20, y=10..36
        c.rrect(3, 10, 15, 27, val=1, fill=False)
        c.vline(4, 12, 34, 1)
        # Animated scrolling leftward return chevrons
        offset = idx % 5
        for k in range(3):
            tx = 18 - ((offset + k * 4) % 13)
            if 6 <= tx <= 24:
                draw_chevron_left(c, tx, 23, 3)
        frames.append(c)
    return frames


def gen_scan_wifi() -> List[PixelCanvas]:
    """12f @ 10fps (loop): 4-ring expanding Wi-Fi sonar, sweeping visor optics & packet stream."""
    frames: List[PixelCanvas] = []
    eye_seq = ["glance_l", "glance_l", "look_up", "look_up", "glance_r", "glance_r",
               "glance_r", "look_up", "glance_l", "normal", "happy_wink", "normal"]
    pkt_path = [(54, 14), (51, 11), (48, 9), (44, 7), (40, 7), (36, 8), (33, 9), (30, 9)]
    ring_radii = (3, 6, 9, 12)
    ring_masks = (
        (0,), (0, 1), (0, 1, 2), (0, 1, 2, 3), (1, 2, 3), (2, 3),
        (3,), (), (0,), (0, 1), (1, 2), (0, 2, 3),
    )

    for idx in range(12):
        c = PixelCanvas()
        p1 = idx % 8
        p2 = (idx + 4) % 8
        draw_senti(
            c,
            cx=20,
            hy=13 + (1 if idx in (2, 8) else 0),
            eye_mode=eye_seq[idx],
            l_wing="tuck",
            r_wing="hold_r" if idx % 3 != 0 else "point_r",
            l_ant=(0, 0, idx in (3, 7, 10)),
            r_ant=(0, -1 if p1 >= 6 else 0, p1 >= 5 or p2 >= 6),
        )
        bx, by = 50, 30
        c.blit_glyph(bx - 1, by - 1, "WIFI_DOT")
        c.vline(bx, by + 2, 43, 1)
        c.hline(bx - 3, bx + 3, 43, 1)

        for r_idx in ring_masks[idx]:
            draw_wave_arc(c, bx, by - 2, ring_radii[r_idx], direction="up")

        for p_idx in (p1, p2):
            px, py = pkt_path[p_idx]
            c.rect(px, py, 2, 2, 1, fill=True)
            if p_idx > 0:
                tx, ty = pkt_path[p_idx - 1]
                c.set(tx + 1, ty + 1, 1)
        frames.append(c)
    return frames


def gen_portal_lure() -> List[PixelCanvas]:
    """12f @ 8fps (loop): shades Senti dangling a pulsing Evil-Twin AP honeypot lure & lock."""
    frames: List[PixelCanvas] = []
    for idx in range(12):
        c = PixelCanvas()
        swing = (-2, -1, 0, 1, 2, 2, 1, 0, -1, -2, -1, 0)[idx]
        draw_senti(
            c,
            cx=19,
            hy=13,
            eye_mode="shades" if idx != 10 else "happy_wink",
            shades_glint=idx % 6,
            l_wing="tuck",
            r_wing="hold_r",
            l_ant=(0, 0, idx % 4 == 0),
            r_ant=(0, 0, idx % 3 == 0),
        )
        # Rod extending from right wing to swinging AP lure
        rx, ry = 31, 26
        lx, ly = 48 + swing, 17
        c.line(rx, ry, lx, 11, 1)
        c.vline(lx, 11, ly, 1)
        c.blit_glyph(lx - 2, ly, "LOCK_PAD")
        # Pulsing honey-pot lure rings around padlock
        ring_r = 6 + (idx % 3) * 3
        draw_wave_arc(c, lx, ly + 3, ring_r - 2, direction="left")
        draw_wave_arc(c, lx, ly + 3, ring_r - 2, direction="right")
        if idx % 2 == 0:
            c.blit_glyph(lx - 1, 4, "STAR_SM")
        frames.append(c)
    return frames


def gen_scan_ble() -> List[PixelCanvas]:
    """12f @ 10fps (loop): orbiting diamond BLE rune, 3-stage brackets, hopping discovery pips."""
    frames: List[PixelCanvas] = []
    wing_seq = ["point_r", "hold_r", "up", "hold_r", "point_r", "hold_r",
                "up", "hold_r", "point_r", "hold_r", "salute", "hold_r"]
    eye_seq = ["glance_r", "glance_r", "normal", "glance_r", "wide", "glance_r",
               "glance_r", "normal", "happy_wink", "glance_r", "wide", "normal"]
    bracket_stages = ((1,), (1, 2), (2, 3), (3,), (1,), (1, 2), (2, 3), (3,), (1, 2), (2, 3), (1, 3), (2,))
    node_xs = (37, 44, 51, 58)

    for idx in range(12):
        c = PixelCanvas()
        draw_senti(
            c,
            cx=20,
            hy=13,
            eye_mode=eye_seq[idx],
            l_wing="tuck",
            r_wing=wing_seq[idx],
            l_ant=(0, 0, idx % 4 == 0),
            r_ant=(0, 0, idx % 4 == 2),
        )
        cx_d, cy_d = 49, 15
        phase = idx % 4
        if phase == 2:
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
            else:
                for sx, sy in ((cx_d, cy_d - 6), (cx_d, cy_d + 6), (cx_d - 6, cy_d), (cx_d + 6, cy_d)):
                    c.set(sx, sy, 1)
            c.blit_glyph(47, 11, "BLE_RUNE", val=1)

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

        active_node = idx % 4
        for k, nx in enumerate(node_xs):
            if k == active_node:
                ny = 31 if idx % 2 == 0 else 33
                c.rect(nx, ny, 3, 3, 1, fill=True)
                c.set(nx + 1, ny - 2, 1)
            else:
                c.rect(nx, 37, 2, 2, 1, fill=False)
        frames.append(c)
    return frames


def gen_rf_nrf24() -> List[PixelCanvas]:
    """12f @ 12fps (loop): 2.4GHz 8-channel waterfall hopper + dual burst sparks."""
    frames: List[PixelCanvas] = []
    waterfall = (
        (3, 7, 12, 5, 9, 4, 11, 6),
        (6, 4, 9, 13, 7, 10, 5, 8),
        (11, 9, 4, 7, 14, 6, 8, 10),
        (5, 13, 7, 10, 4, 12, 9, 5),
        (8, 5, 13, 4, 8, 7, 14, 9),
        (12, 6, 8, 11, 5, 13, 6, 11),
        (4, 10, 6, 9, 13, 5, 10, 7),
        (9, 12, 5, 6, 10, 8, 13, 12),
        (7, 6, 14, 8, 4, 11, 7, 6),
        (13, 8, 6, 12, 7, 5, 11, 9),
        (5, 11, 9, 5, 12, 9, 4, 13),
        (10, 5, 7, 11, 6, 12, 8, 4),
    )

    for idx in range(12):
        c = PixelCanvas()
        hop_ch = (idx * 3) % 8
        draw_senti(
            c,
            cx=18,
            hy=13 if idx % 2 == 0 else 12,
            eye_mode="focused",
            l_wing="out" if idx % 2 == 0 else "tuck",
            r_wing="point_r",
            l_ant=(0, -1 if idx % 3 == 0 else 0, idx % 2 == 0),
            r_ant=(1, -1 if idx % 2 == 0 else 0, True),
        )
        draw_antenna_spark(c, 28, 7, 1)
        # Spectrum analyzer frame at right (x=34..61, y=7..40)
        c.rect(34, 7, 28, 33, 1, fill=False)
        for ch_idx, bh in enumerate(waterfall[idx]):
            bx = 36 + ch_idx * 3
            bar_h = min(24, bh * 2)
            c.rect(bx, 37 - bar_h, 2, bar_h, 1, fill=True)
            if ch_idx == hop_ch:
                c.rect(bx, 9, 2, 2, 1, fill=True)
        frames.append(c)
    return frames


def gen_rf_tx_subghz() -> List[PixelCanvas]:
    """12f @ 12fps (loop): focused charge, lightning tips, 4-stage waves, OOK/FSK waveform & crest."""
    frames: List[PixelCanvas] = []
    spec_bars = (
        (1, 2, 3, 2, 1), (2, 4, 5, 4, 2), (4, 6, 5, 6, 4), (6, 5, 7, 5, 6),
        (5, 7, 6, 7, 5), (7, 5, 7, 5, 7), (4, 6, 4, 6, 4), (2, 4, 3, 4, 2),
        (3, 5, 6, 5, 3), (6, 4, 7, 4, 6), (5, 7, 4, 7, 5), (2, 3, 2, 3, 2),
    )
    wave_stages = (
        (), (4,), (4, 7), (4, 7, 10), (7, 10, 13), (4, 10, 13),
        (4, 7, 13), (10, 13), (4, 7), (7, 10), (4,), (10,),
    )

    for idx in range(12):
        c = PixelCanvas()
        hy = 13 if idx in (0, 1, 5, 7, 11) else 12
        if idx in (0, 11):
            lw, rw, la, ra = "tuck", "tuck", (1, 0, False), (-1, 0, False)
        elif idx in (4, 5, 8, 9):
            lw, rw, la, ra = "up", "up", (-1, -1, True), (1, -1, True)
        else:
            lw, rw, la, ra = "out", "out", (-1, 0, True), (1, 0, True)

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
        if idx in (2, 3, 4, 5, 8, 9):
            draw_antenna_spark(c, 22 + la[0], hy - 5 + la[1], -1)
            draw_antenna_spark(c, 42 + ra[0], hy - 5 + ra[1], 1)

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

        for b_idx, bh in enumerate(spec_bars[idx]):
            c.rect(26 + b_idx * 3, 7 - bh, 2, bh, 1, fill=True)
        # Scrolling OOK pulse train at very bottom (y=46..47)
        for px in range(6, 58, 4):
            hi = ((px // 4 + idx) % 3) == 0
            c.hline(px, px + 2, 46 if hi else 47, 1)
        frames.append(c)
    return frames


def gen_ir_blast() -> List[PixelCanvas]:
    """10f @ 12fps (loop): diode charge glint -> kickback -> laser beam -> triple IR chevrons -> star."""
    frames: List[PixelCanvas] = []
    for idx in range(10):
        c = PixelCanvas()
        recoil = -2 if idx in (2, 3) else (-1 if idx == 4 else 0)
        draw_senti(
            c,
            cx=19 + recoil,
            hy=13,
            eye_mode="wide" if idx == 2 else "focused",
            l_wing="tuck",
            r_wing="hold_r",
            r_ant=(0, 0, idx in (1, 2, 3, 4, 5)),
        )
        gx, gy = 32 + recoil, 24
        c.rect(gx, gy, 7, 5, 1, fill=True)
        c.set(gx + 1, gy + 1, 0)
        c.set(gx + 1, gy + 3, 0)
        c.rect(gx + 7, gy + 1, 2, 3, 1, fill=True)

        tip_x = gx + 10
        cy = gy + 2
        if idx == 0:
            c.set(tip_x, cy, 1)
            c.set(tip_x - 1, cy - 1, 1)
            c.set(tip_x - 1, cy + 1, 1)
        elif idx == 1:
            c.hline(tip_x - 1, tip_x + 3, cy, 1)
            c.vline(tip_x, cy - 3, cy + 3, 1)
        elif idx == 2:
            c.line(tip_x, cy, 58, cy - 6, 1)
            c.hline(tip_x, 60, cy, 1)
            c.line(tip_x, cy, 58, cy + 6, 1)
        elif idx == 3:
            c.line(tip_x, cy, 59, cy - 7, 1)
            c.hline(tip_x, 61, cy, 1)
            c.line(tip_x, cy, 59, cy + 7, 1)
            draw_chevron_right(c, 45, cy, 2)
        elif idx in (4, 5):
            shift = (idx - 4) * 3
            draw_chevron_right(c, 43 + shift, cy, 2)
            draw_chevron_right(c, 49 + shift, cy, 4)
            draw_chevron_right(c, 55 + shift, cy, 6)
            if idx == 5:
                c.blit_glyph(58, cy - 2, "STAR_SM")
        elif idx == 6:
            draw_chevron_right(c, 51, cy, 5)
            draw_chevron_right(c, 57, cy, 7)
            c.blit_glyph(56, cy - 2, "STAR_BIG")
        elif idx == 7:
            c.blit_glyph(56, cy - 2, "STAR_BIG")
            c.set(53, cy - 7, 1)
            c.set(53, cy + 7, 1)
            c.set(60, cy - 5, 1)
        elif idx == 8:
            c.blit_glyph(57, cy - 1, "STAR_SM")
        else:
            c.set(tip_x, cy, 1)
        frames.append(c)
    return frames


def gen_nfc_read() -> List[PixelCanvas]:
    """10f @ 8fps (loop): smartcard glides -> 3-stage coil coupling -> bright UID invert flash -> wink."""
    frames: List[PixelCanvas] = []
    kx_seq = (48, 46, 44, 42, 42, 42, 43, 45, 47, 48)
    eye_seq = ("glance_r", "glance_r", "glance_r", "wide", "wide",
               "happy_wink", "happy", "happy", "glance_r", "normal")
    wave_stages = ((), (3,), (3, 6), (3, 6, 9), (6, 9), (3, 6, 9), (9,), (), (), ())

    for idx in range(10):
        c = PixelCanvas()
        draw_senti(
            c,
            cx=19,
            hy=13,
            eye_mode=eye_seq[idx],
            l_wing="tuck",
            r_wing="hold_r" if idx not in (5, 6) else "salute",
            l_ant=(0, 0, idx in (4, 5, 6)),
            r_ant=(0, 0, idx in (2, 3, 4, 5, 6)),
        )
        kx = kx_seq[idx]
        ky = 17
        inv_flash = idx in (4, 5)
        c.rrect(kx, ky, 15, 20, val=1, fill=inv_flash)
        fg_card = 0 if inv_flash else 1
        c.rect(kx + 3, ky + 5, 4, 4, fg_card, fill=True)
        c.hline(kx + 3, kx + 11, ky + 13, fg_card)
        c.hline(kx + 3, kx + 9, ky + 16, fg_card)

        for r in wave_stages[idx]:
            draw_wave_arc(c, 32, 26, r, direction="right")

        if idx in (4, 6):
            c.blit_glyph(kx + 5, 8, "STAR_SM")
        elif idx == 5:
            c.blit_glyph(kx + 4, 6, "STAR_BIG")
        frames.append(c)
    return frames


def gen_usb_hid() -> List[PixelCanvas]:
    """12f @ 12fps (loop): double-glint shades -> frantic cyber typing -> scrolled >_ payload terminal."""
    frames: List[PixelCanvas] = []
    sparks = (
        ((42, 28), (52, 25)), ((45, 26), (50, 23)), ((48, 24), (54, 27)), ((43, 22), (49, 25)),
        ((46, 28), (55, 22)), ((41, 25), (51, 27)), ((49, 23), (53, 21)), ((44, 27), (56, 24)),
        ((47, 25), (52, 22)), ((42, 24), (55, 26)), ((45, 22), (51, 28)), ((48, 26), (54, 23)),
    )

    for idx in range(12):
        c = PixelCanvas()
        lw = "type_up" if idx % 2 == 0 else "type_down"
        rw = "type_down" if idx % 2 == 0 else "type_up"
        hy = 13 if idx % 4 == 2 else 12
        draw_senti(
            c,
            cx=21,
            hy=hy,
            eye_mode="shades",
            shades_glint=idx % 8,
            l_wing=lw,
            r_wing=rw,
            l_ant=(0, 0, idx % 4 == 0),
            r_ant=(0, 0, idx % 4 == 2),
        )
        tx, ty = 37, 5
        c.rrect(tx, ty, 23, 15, val=1, fill=False)
        c.hline(tx + 1, tx + 21, ty + 3, 1)
        c.set(tx + 3, ty + 1, 1)
        c.set(tx + 5, ty + 1, 1)
        c.blit_glyph(tx + 3, ty + 6, "PROMPT_GT")
        typed_len = (idx // 2) * 2 + 1
        c.hline(tx + 7, min(tx + 20, tx + 7 + typed_len - 1), ty + 8, 1)
        if idx % 2 == 0:
            c.hline(tx + 7, min(tx + 18, tx + 7 + (idx % 7) + 2), ty + 11, 1)

        kx, ky = 35, 32
        c.rrect(kx, ky, 25, 10, val=1, fill=False)
        for rx in range(kx + 2, kx + 22, 3):
            c.hline(rx, rx + 1, ky + 2, 1)
            c.hline(rx, rx + 1, ky + 4, 1)
        c.hline(kx + 6, kx + 18, ky + 7, 1)
        active_k = kx + 2 + ((idx * 3) % 18)
        c.set(active_k, ky + 2 + (idx % 2) * 2, 0)
        c.set(active_k, ky - 2, 1)

        for sx, sy in sparks[idx]:
            c.rect(sx, sy, 2, 2, 1, fill=(sx % 2 == 0))
        frames.append(c)
    return frames


def gen_gps_search() -> List[PixelCanvas]:
    """12f @ 8fps (loop): orbital satellites -> rotating dish -> lock downlink beam & fix starburst."""
    frames: List[PixelCanvas] = []
    sat_positions = (
        (29, 8), (33, 5), (38, 3), (43, 2), (48, 4), (50, 7),
        (46, 9), (40, 8), (35, 6), (31, 4), (37, 3), (44, 5),
    )

    for idx in range(12):
        c = PixelCanvas()
        draw_senti(
            c,
            cx=17,
            hy=14,
            eye_mode="happy_wink" if idx in (8, 9) else ("happy" if idx in (6, 7) else "look_up"),
            l_wing="tuck",
            r_wing="hold_r" if idx < 7 else "salute",
            l_ant=(0, 0, idx in (6, 7, 8)),
            r_ant=(0, 0, idx % 2 == 1),
        )
        c.line(31, 35, 34, 43, 1)
        c.line(37, 35, 34, 43, 1)
        c.line(29, 30, 35, 36, 1)
        c.line(30, 29, 36, 35, 1)
        c.line(33, 32, 38, 27, 1)
        c.rect(38, 26, 2, 2, 1, fill=True)

        if idx in (0, 1, 2, 10, 11):
            draw_wave_arc(c, 38, 25, 4, direction="diag_ur")
        if idx in (1, 2, 3, 11):
            draw_wave_arc(c, 38, 25, 7, direction="diag_ur")
        if idx in (2, 3, 4):
            draw_wave_arc(c, 38, 25, 10, direction="diag_ur")

        sx, sy = sat_positions[idx]
        c.blit_glyph(sx, sy, "SAT_BODY")
        sat_tx, sat_ty = sx + 6, sy + 5

        if idx in (4, 5):
            for t in (1, 2, 4, 5):
                bx = sat_tx + (39 - sat_tx) * t // 6
                by = sat_ty + (25 - sat_ty) * t // 6
                c.rect(bx, by, 2, 2, 1, fill=True)
        elif idx in (6, 7):
            c.line(sat_tx, sat_ty, 39, 25, 1)
            c.blit_glyph(36, 18, "STAR_BIG")
        elif idx in (8, 9):
            c.blit_glyph(37, 18, "STAR_SM")
            c.blit_glyph(52, 14, "STAR_BIG")
        frames.append(c)
    return frames


def gen_settings_gear() -> List[PixelCanvas]:
    """10f @ 8fps (loop): rotating 8-tooth cyber gear + live calibration slider tuned by Senti."""
    frames: List[PixelCanvas] = []
    knob_seq = (38, 41, 44, 47, 50, 53, 50, 47, 44, 41)
    for idx in range(10):
        c = PixelCanvas()
        draw_senti(
            c,
            cx=19,
            hy=13,
            eye_mode="happy_wink" if idx in (5, 6) else "focused",
            l_wing="tuck",
            r_wing="hold_r" if idx % 2 == 0 else "point_r",
            l_ant=(0, 0, idx % 3 == 0),
            r_ant=(0, 0, True),
        )
        # Main spinning cyber gear at (48, 17)
        draw_gear(c, 48, 16, 7, idx)
        # Interlocking secondary mini-gear at (36, 25)
        draw_gear(c, 36, 24, 4, idx + 1)
        # Calibration slider bar along bottom-right
        c.rrect(36, 35, 22, 5, val=1, fill=False)
        kx = knob_seq[idx]
        c.rect(kx, 34, 4, 7, 1, fill=True)
        frames.append(c)
    return frames


def gen_webui_online() -> List[PixelCanvas]:
    """12f @ 10fps (loop): 6-bar equalizer browser + live orbital dot + duplex TX/RX packets."""
    frames: List[PixelCanvas] = []
    eye_seq = ("glance_r", "glance_r", "normal", "glance_r", "wide", "happy_wink",
               "happy", "glance_r", "normal", "glance_r", "happy_wink", "normal")
    eq_heights = (
        (2, 5, 3, 6, 4), (4, 7, 5, 4, 6), (6, 4, 7, 5, 3), (5, 3, 6, 7, 5),
        (3, 6, 4, 5, 7), (7, 5, 2, 6, 4), (5, 7, 4, 3, 6), (3, 4, 6, 5, 2),
        (4, 6, 7, 4, 5), (6, 5, 3, 7, 6), (2, 7, 5, 4, 7), (5, 4, 6, 5, 3),
    )

    for idx in range(12):
        c = PixelCanvas()
        draw_senti(
            c,
            cx=15,
            hy=13,
            eye_mode=eye_seq[idx],
            l_wing="tuck",
            r_wing="point_r",
            l_ant=(0, 0, idx in (7, 11)),
            r_ant=(0, 0, idx % 3 == 0),
        )
        wx, wy, ww, wh = 34, 9, 27, 28
        c.rrect(wx, wy, ww, wh, val=1, fill=False)
        c.hline(wx + 1, wx + ww - 2, wy + 5, 1)
        c.set(wx + 3, wy + 2, 1)
        c.set(wx + 6, wy + 2, 1)
        c.set(wx + 9, wy + 2, 1)
        if idx % 3 == 0:
            c.rect(wx + ww - 5, wy + 2, 2, 2, 1, fill=True)

        c.rect(wx + 3, wy + 8, 8, 6, 1, fill=False)
        c.hline(wx + 13, wx + 23, wy + 9, 1)
        c.hline(wx + 13, wx + 20, wy + 12, 1)
        c.hline(wx + 3, wx + 23, wy + 16, 1)

        for b_idx, bh in enumerate(eq_heights[idx]):
            bx = wx + 3 + b_idx * 4 + (1 if b_idx >= 3 else 0)
            c.rect(bx, wy + 25 - bh, 3, bh, 1, fill=True)

        c.line(26, 9, 33, 13, 1)
        step = idx % 6 if (idx % 12) < 6 else (5 - (idx % 6))
        px = 26 + step
        py = 9 + (step * 4) // 6
        c.rect(px, py, 2, 2, 1, fill=True)
        frames.append(c)
    return frames


def gen_files_browse() -> List[PixelCanvas]:
    """10f @ 8fps (loop): flipping LittleFS/SD data pages + sweeping hex scan beam."""
    frames: List[PixelCanvas] = []
    for idx in range(10):
        c = PixelCanvas()
        draw_senti(
            c,
            cx=18,
            hy=13,
            eye_mode="glance_r" if idx % 5 != 4 else "happy_wink",
            l_wing="tuck",
            r_wing="hold_r",
            l_ant=(0, 0, idx in (2, 7)),
            r_ant=(0, 0, idx % 2 == 0),
        )
        # Folder tab icon at top-right
        c.blit_glyph(41, 7, "FOLDER_ICON")
        # Document page frame + animated scan line
        px, py = 36, 16
        c.rrect(px, py, 21, 23, val=1, fill=False)
        for row in range(4):
            ry = py + 4 + row * 4
            w = 13 if row != 2 else 9
            c.hline(px + 3, px + 3 + w, ry, 1)
        beam_y = py + 3 + ((idx * 2) % 16)
        c.hline(px + 1, px + 19, beam_y, 1)
        if idx % 3 == 0:
            c.blit_glyph(54, 8, "STAR_SM")
        frames.append(c)
    return frames


def gen_cli_terminal() -> List[PixelCanvas]:
    """10f @ 10fps (loop): glowing UART0/USB console with blinking cursor & streaming log lines."""
    frames: List[PixelCanvas] = []
    for idx in range(10):
        c = PixelCanvas()
        draw_senti(
            c,
            cx=18,
            hy=13,
            eye_mode="shades" if idx < 8 else "happy_wink",
            shades_glint=idx % 6,
            l_wing="type_up" if idx % 2 == 0 else "type_down",
            r_wing="type_down" if idx % 2 == 0 else "type_up",
            l_ant=(0, 0, idx % 4 == 1),
            r_ant=(0, 0, idx % 4 == 3),
        )
        tx, ty = 34, 9
        c.rrect(tx, ty, 27, 29, val=1, fill=False)
        c.hline(tx + 1, tx + 25, ty + 4, 1)
        c.blit_glyph(tx + 3, ty + 7, "PROMPT_GT")
        # Animated scrolling serial lines
        scroll = idx % 4
        for line_i in range(4):
            ly = ty + 8 + line_i * 5
            lw = 6 + ((line_i + scroll) * 5) % 12
            sx = tx + 8 if line_i == 0 else tx + 3
            c.hline(sx, min(tx + 24, sx + lw), ly, 1)
        if idx % 2 == 0:
            c.rect(tx + 21, ty + 23, 3, 3, 1, fill=True)
        frames.append(c)
    return frames


def gen_success_happy() -> List[PixelCanvas]:
    """12f @ 12fps (one-shot): squish -> rocket soar -> confetti stars + floating heart -> happy wink."""
    frames: List[PixelCanvas] = []
    # F0: Anticipation squish
    f0 = PixelCanvas()
    draw_senti(f0, cx=32, hy=16, eye_mode="happy", l_wing="tuck", r_wing="tuck", l_ant=(0, 1, False), r_ant=(0, 1, False), slump=True)
    frames.append(f0)
    # F1: Rocket launch
    f1 = PixelCanvas()
    draw_senti(f1, cx=32, hy=11, eye_mode="happy", l_wing="out", r_wing="out", feet="jump", l_ant=(0, 0, True), r_ant=(0, 0, True))
    frames.append(f1)
    # F2: Soar up
    f2 = PixelCanvas()
    draw_senti(f2, cx=32, hy=8, eye_mode="happy", l_wing="up", r_wing="up", feet="jump", l_ant=(0, 0, True), r_ant=(0, 0, True))
    f2.blit_glyph(10, 12, "STAR_SM")
    f2.blit_glyph(51, 12, "STAR_SM")
    frames.append(f2)
    # F3..F6: Peak hang + radial sparkle + heart
    for step in range(4):
        f = PixelCanvas()
        hy = 6 if step in (0, 2) else 7
        lw = "up" if step % 2 == 0 else "salute"
        rw = "up" if step % 2 == 0 else "salute"
        draw_senti(f, cx=32, hy=hy, eye_mode="happy", l_wing=lw, r_wing=rw, feet="jump", l_ant=(-1, 0, True), r_ant=(1, 0, True))
        f.blit_glyph(30, step % 2, "HEART")
        if step % 2 == 0:
            f.blit_glyph(6, 7, "STAR_BIG")
            f.blit_glyph(53, 7, "STAR_BIG")
            f.blit_glyph(11, 29, "STAR_SM")
            f.blit_glyph(50, 29, "STAR_SM")
        else:
            f.blit_glyph(7, 8, "STAR_SM")
            f.blit_glyph(54, 8, "STAR_SM")
            f.blit_glyph(10, 28, "STAR_BIG")
            f.blit_glyph(49, 28, "STAR_BIG")
        frames.append(f)
    # F7: Glide down
    f7 = PixelCanvas()
    draw_senti(f7, cx=32, hy=10, eye_mode="happy", l_wing="out", r_wing="out", feet="jump", l_ant=(0, 0, True), r_ant=(0, 0, True))
    f7.blit_glyph(12, 10, "STAR_SM")
    f7.blit_glyph(49, 10, "STAR_SM")
    frames.append(f7)
    # F8: Bounce
    f8 = PixelCanvas()
    draw_senti(f8, cx=32, hy=14, eye_mode="happy", l_wing="salute", r_wing="salute", l_ant=(0, 0, True), r_ant=(0, 0, True), slump=True)
    frames.append(f8)
    # F9..F11: Cheerful wink + heart
    for idx in range(3):
        f = PixelCanvas()
        draw_senti(f, cx=32, hy=12, eye_mode="happy_wink" if idx != 1 else "happy", l_wing="tuck", r_wing="salute", l_ant=(0, 0, True), r_ant=(0, 0, True))
        f.blit_glyph(47, 7 - idx, "HEART")
        frames.append(f)
    return frames


def gen_alert_error() -> List[PixelCanvas]:
    """10f @ 10fps (one-shot): startled hop -> shield slam -> invert strobe -> [!] beacon."""
    frames: List[PixelCanvas] = []
    cx_seq = (21, 19, 23, 21, 20, 22, 21, 20, 21, 21)
    hy_seq = (9, 13, 13, 13, 13, 13, 13, 13, 13, 13)
    eye_seq = ("wide", "wide", "focused", "wide", "focused", "wide", "focused", "wide", "focused", "focused")

    for idx in range(10):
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
        if idx % 2 == 1:
            draw_wave_arc(c, cx_cur - 11, hy_cur - 5, 3, direction="left")
            draw_wave_arc(c, cx_cur + 11, hy_cur - 5, 3, direction="right")

        sx = 35 + (cx_cur - 21)
        sy = 24 if is_hop else 22
        inv = idx in (3, 5, 7)
        c.rrect(sx, sy, 13, 15, val=1, fill=inv)
        emblem_val = 0 if inv else 1
        if not inv:
            c.rrect(sx + 2, sy + 2, 9, 11, val=1, fill=False)
        c.rect(sx + 5, sy + 4, 3, 5, emblem_val, fill=True)
        c.rect(sx + 5, sy + 10, 3, 2, emblem_val, fill=True)

        if idx % 2 == 1:
            c.blit_glyph(48, 5, "SHIELD_ALERT")
        else:
            c.blit_glyph(51, 7, "BANG")
            c.rrect(47, 4, 11, 11, val=1, fill=False)
        frames.append(c)
    return frames


def draw_snorty_pig(
    c: PixelCanvas,
    cx: int = 28,
    by: int = 19,
    snout_twitch: int = 0,
    ear_flop: int = 0,
    tail_up: bool = True,
    eye_mode: str = "normal",
    leg_phase: int = 0,
    ground: bool = True,
) -> None:
    """Draw Snorty the Cyber-Piggy on a crisp 64x48 1-bit pixel grid."""
    if ground:
        draw_perch(c, y=44, x0=4, x1=59)

    body_y = by + (1 if leg_phase == 1 else (-1 if leg_phase == 2 else 0))
    # Plump rounded piggy torso + head silhouette
    c.rrect(cx - 11, body_y, 23, 16, val=0, fill=True)
    c.rrect(cx - 11, body_y, 23, 16, val=1, fill=False)
    # Highlight cyber stripe along back
    c.hline(cx - 6, cx + 2, body_y + 2, 1)
    c.hline(cx - 4, cx + 1, body_y + 4, 1)

    # Floppy ear (top-left of head)
    ey_off = 1 if ear_flop else 0
    c.rrect(cx + 1, body_y - 4 + ey_off, 6, 6, val=1, fill=True)
    c.rect(cx + 2, body_y - 2 + ey_off, 3, 2, 0, fill=True)
    c.rrect(cx - 4, body_y - 3 + (0 if ear_flop else 1), 5, 4, val=1, fill=False)

    # Snout (right-facing cylinder with nostrils)
    sx = cx + 10 + snout_twitch
    sy = body_y + 4
    c.rrect(sx, sy, 8, 8, val=0, fill=True)
    c.rrect(sx, sy, 8, 8, val=1, fill=False)
    c.vline(sx + 4, sy + 2, sy + 5, 1)
    c.set(sx + 6, sy + 3, 1)
    c.set(sx + 6, sy + 5, 1)

    # Expressive piggy eyes
    ex = cx + 5
    ey = body_y + 3
    if eye_mode == "shades":
        c.rect(ex - 2, ey, 9, 4, 1, fill=True)
        c.hline(ex - 1, ex + 1, ey + 1, 0)
        c.hline(ex + 3, ex + 5, ey + 1, 0)
    elif eye_mode == "happy":
        c.hline(ex, ex + 2, ey + 1, 1)
        c.set(ex - 1, ey + 2, 1)
        c.set(ex + 3, ey + 2, 1)
    elif eye_mode == "blink":
        c.hline(ex - 1, ex + 3, ey + 2, 1)
    else:
        c.rect(ex, ey, 3, 3, 1, fill=True)
        c.set(ex + 1, ey + 1, 0)

    # Curly corkscrew tail on rear
    tx = cx - 12
    ty = body_y + 5 + (-1 if tail_up else 1)
    c.set(tx, ty, 1)
    c.set(tx - 1, ty - 1, 1)
    c.set(tx - 2, ty - 2, 1)
    c.set(tx - 3, ty - 1, 1)
    c.set(tx - 2, ty, 1)
    c.set(tx - 1, ty - 1, 1)

    # Four trotters / legs down toward perch (y=44)
    leg_y = body_y + 16
    front_lift = -2 if leg_phase == 2 else 0
    back_lift = -2 if leg_phase == 1 else 0
    c.rect(cx - 8, leg_y + back_lift, 3, max(2, 44 - (leg_y + back_lift)), 1, fill=True)
    c.rect(cx - 2, leg_y, 3, max(2, 44 - leg_y), 1, fill=True)
    c.rect(cx + 4, leg_y + front_lift, 3, max(2, 44 - (leg_y + front_lift)), 1, fill=True)
    c.rect(cx + 8, leg_y, 3, max(2, 44 - leg_y), 1, fill=True)


def gen_snorty_scan() -> List[PixelCanvas]:
    """8f @ 8fps: Snorty Pig trotting while sniffing RF/Wi-Fi scent trails."""
    frames: List[PixelCanvas] = []
    for i in range(8):
        c = PixelCanvas()
        x_off = (i % 4) - 1
        draw_snorty_pig(
            c,
            cx=23 + x_off,
            by=21,
            snout_twitch=1 if i % 2 == 1 else 0,
            ear_flop=i % 2,
            tail_up=(i % 3 != 0),
            eye_mode="blink" if i == 6 else "normal",
            leg_phase=i % 3,
        )
        # Animated sniffing trails & Wi-Fi wave arcs right of snout
        nx = 42 + (i % 2)
        for ring in range(1, 4):
            if (i + ring) % 2 == 0:
                draw_wave_arc(c, nx - 1, 29, ring * 3 + 1, direction="right")
        # Ground truffle/packet scent pips
        for px in range(44 + (i % 3) * 2, 60, 5):
            c.set(px, 41 - ((px + i) % 3), 1)
        c.blit_glyph(5, 5, "WIFI_DOT")
        if i % 2 == 0:
            c.blit_glyph(52, 6, "STAR_SM")
        frames.append(c)
    return frames


def gen_snorty_audit() -> List[PixelCanvas]:
    """8f @ 8fps: Shades Snorty Pig auditing AP encryption lock & distance beam."""
    frames: List[PixelCanvas] = []
    for i in range(8):
        c = PixelCanvas()
        draw_snorty_pig(
            c,
            cx=19,
            by=21,
            snout_twitch=1 if i in (2, 3, 6, 7) else 0,
            ear_flop=(i // 2) % 2,
            tail_up=(i % 2 == 0),
            eye_mode="shades",
            leg_phase=0 if i % 4 < 2 else 1,
        )
        # Lock padlock target on right being swept by horizontal sonar beam
        c.rrect(44, 15, 14, 15, val=1, fill=False)
        c.blit_glyph(48, 20, "LOCK_PAD")
        beam_y = 14 + (i * 2) % 16
        c.line(37, 26, 44, beam_y, 1)
        if i % 2 == 1:
            c.blit_glyph(50, 5, "STAR_SM")
        frames.append(c)
    return frames


def gen_snorty_happy() -> List[PixelCanvas]:
    """8f @ 10fps (one-shot): Snorty celebratory jump with heart and stars."""
    frames: List[PixelCanvas] = []
    jumps = [0, -3, -6, -7, -5, -2, 0, -2]
    for i, dy in enumerate(jumps):
        c = PixelCanvas()
        draw_snorty_pig(
            c,
            cx=27,
            by=21 + dy,
            snout_twitch=i % 2,
            ear_flop=1 if dy < -2 else 0,
            tail_up=(i % 2 == 0),
            eye_mode="happy",
            leg_phase=2 if dy < -2 else 0,
        )
        c.blit_glyph(11, 6 + (i % 2), "HEART")
        c.blit_glyph(49, 5 if i % 2 == 0 else 8, "STAR_BIG")
        if i in (2, 3, 4, 5):
            c.blit_glyph(54, 18, "STAR_SM")
        frames.append(c)
    return frames


def gen_wps_pairing() -> List[PixelCanvas]:
    """8f @ 8fps: Router push-button WPS PBC pairing arc to Sentinel-S3."""
    frames: List[PixelCanvas] = []
    for i in range(8):
        c = PixelCanvas()
        draw_perch(c, y=44, x0=5, x1=58)
        # Router box on left with dual antennas + pulsing PBC button
        c.rrect(6, 28, 16, 12, val=1, fill=False)
        c.vline(9, 20, 28, 1)
        c.vline(18, 20, 28, 1)
        c.rect(10, 32, 8, 4, 1, fill=(i % 2 == 1))
        # Press finger indicator above button on early frames
        if i % 4 < 2:
            c.vline(14, 23, 27, 1)
            c.line(12, 26, 14, 28, 1)
            c.line(16, 26, 14, 28, 1)
        # Traveling WPS sync dots toward Sentinel owl
        dot_x = 25 + (i * 2) % 14
        c.rect(dot_x, 32, 3, 2, 1, fill=True)
        draw_wave_arc(c, 22, 33, 3 + (i % 3) * 2, direction="right")
        # Senti receiving on right
        draw_senti(
            c,
            cx=48,
            hy=14,
            eye_mode="happy" if i >= 6 else "focused",
            l_wing="up" if i % 2 == 0 else "tuck",
            r_wing="tuck",
            l_ant=(-1, 0, True),
            r_ant=(1, 0, i % 2 == 1),
            perch=False,
        )
        frames.append(c)
    return frames


def gen_deauth_alert() -> List[PixelCanvas]:
    """8f @ 10fps: Passive Deauth / Jam defense shield radar watch."""
    frames: List[PixelCanvas] = []
    for i in range(8):
        c = PixelCanvas()
        draw_senti(
            c,
            cx=23,
            hy=12,
            eye_mode="wide" if i % 2 == 0 else "focused",
            l_wing="out" if i % 2 == 0 else "tuck",
            r_wing="point_r",
            l_ant=(-1, -1, True),
            r_ant=(1, -1, True),
        )
        inv = i % 2 == 1
        c.rrect(41, 16, 16, 18, val=1, fill=inv)
        c.blit_glyph(45, 20, "SHIELD_ALERT", val=0 if inv else 1)
        if i % 2 == 0:
            c.blit_glyph(51, 5, "BANG")
        draw_ring(c, 49, 25, 9 + (i % 3) * 2)
        frames.append(c)
    return frames


def gen_lan_scan() -> List[PixelCanvas]:
    """8f @ 8fps: Local LAN subnet star-topology host & port probe."""
    frames: List[PixelCanvas] = []
    nodes = [(11, 11), (52, 11), (11, 35), (52, 35)]
    for i in range(8):
        c = PixelCanvas()
        # Central hub router
        c.rrect(26, 18, 12, 12, val=1, fill=(i % 4 == 0))
        c.rect(29, 21, 6, 6, 0 if i % 4 == 0 else 1, fill=False)
        for n_idx, (nx, ny) in enumerate(nodes):
            c.line(32, 24, nx, ny, 1)
            active = (i % 4 == n_idx)
            c.rrect(nx - 4, ny - 3, 9, 7, val=1, fill=active)
            if not active:
                c.set(nx, ny, 1)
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
    ScenarioSpec("BOOT_SPLASH", "boot_splash", "BOBO BOOT", 10, True, "Sleep -> visor laser -> halo ring -> B-S3 salute", gen_boot_splash),
    ScenarioSpec("IDLE_CHILL", "idle_chill", "BOBO IDLE", 5, False, "Breathe, blink, look L/R, hop & happy wink", gen_idle_chill),
    ScenarioSpec("SLEEP", "sleep", "BOBO SLEEP", 4, False, "Slump breathe, crescent moon, stars & Zzz bubbles", gen_sleep),
    ScenarioSpec("MENU_HOP_NEXT", "menu_hop_next", "NEXT OPT", 16, True, "Rightward cyber-owl dash between menu options", gen_menu_hop_next),
    ScenarioSpec("MENU_HOP_PREV", "menu_hop_prev", "PREV OPT", 16, True, "Leftward cyber-owl dash between menu options", gen_menu_hop_prev),
    ScenarioSpec("OPTION_SELECT", "option_select", "SELECT!", 16, True, "Focus lock, radial pulse ring & confirm salute", gen_option_select),
    ScenarioSpec("MENU_BACK", "menu_back", "GO BACK", 10, False, "Exit portal doorway & scrolling << return arrows", gen_menu_back),
    ScenarioSpec("SCAN_WIFI", "scan_wifi", "WIFI SCAN", 10, False, "4-ring Wi-Fi sonar, eye sweep & packet stream", gen_scan_wifi),
    ScenarioSpec("PORTAL_LURE", "portal_lure", "CAPTIVE AP", 8, False, "Shades owl dangling pulsing honeypot AP lure", gen_portal_lure),
    ScenarioSpec("SCAN_BLE", "scan_ble", "BLE SCAN", 10, False, "Pulsing diamond BLE rune, 3-stage brackets & pips", gen_scan_ble),
    ScenarioSpec("RF_NRF24", "rf_nrf24", "NRF24 2.4G", 12, False, "8-band 2.4GHz waterfall hopper & spark bursts", gen_rf_nrf24),
    ScenarioSpec("RF_TX_SUBGHZ", "rf_tx_subghz", "SUBGHZ TX", 12, False, "Focused charge, lightning, shockwaves & OOK strip", gen_rf_tx_subghz),
    ScenarioSpec("IR_BLAST", "ir_blast", "IR BLAST", 12, False, "Diode charge, recoil, laser cone & IR chevrons", gen_ir_blast),
    ScenarioSpec("NFC_READ", "nfc_read", "NFC READ", 8, False, "Smartcard slide, 3-stage coil, UID invert flash & wink", gen_nfc_read),
    ScenarioSpec("USB_HID", "usb_hid", "USB HID", 12, False, "Shades double glint, rapid typing & >_ terminal", gen_usb_hid),
    ScenarioSpec("GPS_SEARCH", "gps_search", "GPS LOCK", 8, False, "Orbital satellite, dish pings, downlink & lock star", gen_gps_search),
    ScenarioSpec("SETTINGS_GEAR", "settings_gear", "SETTINGS", 8, False, "Rotating interlocking gears & tuning slider bar", gen_settings_gear),
    ScenarioSpec("WEBUI_ONLINE", "webui_online", "WEBUI LIVE", 10, False, "Live browser equalizer, duplex packets & wink", gen_webui_online),
    ScenarioSpec("FILES_BROWSE", "files_browse", "FILES SD", 8, False, "Storage folder, hex page & scanning beam", gen_files_browse),
    ScenarioSpec("CLI_TERMINAL", "cli_terminal", "SERIAL CLI", 10, False, "UART/USB terminal window & scrolling hex stream", gen_cli_terminal),
    ScenarioSpec("SUCCESS_HAPPY", "success_happy", "SUCCESS!", 12, True, "Squish, soar, heart, confetti stars & wink", gen_success_happy),
    ScenarioSpec("ALERT_ERROR", "alert_error", "ALERT!", 10, True, "Startled hop, defense shield invert & ! beacon", gen_alert_error),
    ScenarioSpec("SNORTY_SCAN", "snorty_scan", "SNORTY SNIFF", 8, False, "Snorty piggy trotting & sniffing RF scent trails", gen_snorty_scan),
    ScenarioSpec("SNORTY_AUDIT", "snorty_audit", "SNORTY AUDIT", 8, False, "Shades Snorty auditing AP padlock & distance beam", gen_snorty_audit),
    ScenarioSpec("SNORTY_HAPPY", "snorty_happy", "SNORTY OINK!", 10, True, "Snorty celebratory leap with heart & stars", gen_snorty_happy),
    ScenarioSpec("WPS_PAIRING", "wps_pairing", "WPS PBC...", 8, False, "Router push-button WPS onboarding waves to Senti", gen_wps_pairing),
    ScenarioSpec("DEAUTH_ALERT", "deauth_alert", "DEAUTH MON", 10, False, "Defense shield radar watching for deauth bursts", gen_deauth_alert),
    ScenarioSpec("LAN_SCAN", "lan_scan", "LAN HOSTS", 8, False, "Subnet hub pinging LAN hosts & probing open ports", gen_lan_scan),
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
    lines.append("// BOBO (BOBO Cyber-Owl) 64x48 1-bit U8g2 XBM PROGMEM frames (LSB-first per byte)")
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
    draw_pixel_text(sheet, 18, 14, f"BOBO 64X48 CYBER-OWL STORYBOARD ({len(SCENARIOS)} SCENARIOS / {total_frames} FRAMES)", fg_accent, scale=2)
    draw_pixel_text(sheet, 18, 32, "BOBO-S3 PROGMEM U8G2 XBM (384 B/FRAME)", fg_muted, scale=2)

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
