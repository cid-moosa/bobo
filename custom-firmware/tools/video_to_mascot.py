#!/usr/bin/env python3
"""Convert user MP4/GIF/PNG/image sequences into 64x48 1-bit U8g2 XBM PROGMEM arrays.

Supports:
  - Video files (.mp4, .mov, .avi, .webm, .mkv) via ffmpeg + Pillow
  - Animated image containers (.gif, .webp, .apng) via Pillow
  - Single image files or sorted directories of PNG/JPG/BMP frames via Pillow

Outputs a UNIT_TEST-safe, ESP32 PROGMEM-compatible C++ header containing 64x48
LSB-first XBM bitmap arrays (384 bytes/frame) ready for U8g2::drawXBMP() and
MascotAnimator::MascotScenarioMeta integration.
"""

from __future__ import annotations

import argparse
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile
from typing import List, Optional, Sequence, Tuple

from PIL import Image, ImageOps, ImageSequence

VIDEO_EXTENSIONS = {".mp4", ".mov", ".avi", ".mkv", ".webm", ".m4v"}
IMAGE_EXTENSIONS = {".png", ".jpg", ".jpeg", ".bmp", ".gif", ".webp", ".apng", ".tga"}

BAYER_4X4 = (
    (0, 8, 2, 10),
    (12, 4, 14, 6),
    (3, 11, 1, 9),
    (15, 7, 13, 5),
)


def sanitize_c_symbol(name: str) -> str:
    cleaned = re.sub(r"[^a-zA-Z0-9_]+", "_", name.strip()).strip("_").lower()
    if not cleaned:
        cleaned = "custom_mascot"
    if cleaned[0].isdigit():
        cleaned = f"m_{cleaned}"
    return cleaned


def extract_video_frames(
    video_path: pathlib.Path,
    fps: int,
    max_frames: int,
    ffmpeg_bin: Optional[str] = None,
) -> List[Image.Image]:
    exe = ffmpeg_bin or shutil.which("ffmpeg")
    if not exe:
        raise RuntimeError(
            "ffmpeg is required for video inputs (.mp4/.mov/.webm) but was not found on PATH. "
            "Pass --ffmpeg-bin or convert to GIF/PNG frames first."
        )

    with tempfile.TemporaryDirectory(prefix="senti_vid_") as tmpdir:
        out_pattern = str(pathlib.Path(tmpdir) / "frame_%04d.png")
        cmd = [
            exe,
            "-y",
            "-v",
            "error",
            "-i",
            str(video_path),
            "-vf",
            f"fps={fps}",
            "-frames:v",
            str(max_frames),
            out_pattern,
        ]
        proc = subprocess.run(cmd, capture_output=True, text=True, check=False)
        if proc.returncode != 0:
            raise RuntimeError(f"ffmpeg failed ({proc.returncode}): {proc.stderr.strip()}")

        frame_files = sorted(pathlib.Path(tmpdir).glob("frame_*.png"))
        if not frame_files:
            raise RuntimeError(f"ffmpeg produced zero frames from {video_path}")
        frames: List[Image.Image] = []
        for fpath in frame_files[:max_frames]:
            with Image.open(fpath) as im:
                frames.append(im.convert("RGBA"))
        return frames


def load_input_frames(
    input_path: pathlib.Path,
    fps: int,
    max_frames: int,
    ffmpeg_bin: Optional[str],
) -> List[Image.Image]:
    if not input_path.exists():
        raise FileNotFoundError(f"Input path does not exist: {input_path}")

    if input_path.is_dir():
        files = sorted(
            p for p in input_path.iterdir()
            if p.is_file() and p.suffix.lower() in IMAGE_EXTENSIONS
        )
        if not files:
            raise RuntimeError(f"No image frames found in directory: {input_path}")
        frames: List[Image.Image] = []
        for fpath in files[:max_frames]:
            with Image.open(fpath) as im:
                frames.append(im.convert("RGBA"))
        return frames

    suffix = input_path.suffix.lower()
    if suffix in VIDEO_EXTENSIONS:
        return extract_video_frames(input_path, fps=fps, max_frames=max_frames, ffmpeg_bin=ffmpeg_bin)

    if suffix in IMAGE_EXTENSIONS:
        frames = []
        with Image.open(input_path) as im:
            raw_frames = [frame.convert("RGBA") for frame in ImageSequence.Iterator(im)]
        if len(raw_frames) <= max_frames:
            return raw_frames
        # Uniformly sample down to max_frames preserving start/end beats
        step = len(raw_frames) / float(max_frames)
        for i in range(max_frames):
            frames.append(raw_frames[int(i * step)])
        return frames

    raise RuntimeError(f"Unsupported input format '{suffix}': {input_path}")


def fit_frame(im: Image.Image, width: int, height: int, fit_mode: str, bg_luma: int) -> Image.Image:
    # Composite alpha onto chosen background before grayscale luminance conversion
    bg_rgba = (bg_luma, bg_luma, bg_luma, 255)
    flat = Image.alpha_composite(Image.new("RGBA", im.size, bg_rgba), im).convert("L")

    if fit_mode == "stretch":
        return flat.resize((width, height), Image.Resampling.BILINEAR)
    if fit_mode == "cover":
        return ImageOps.fit(flat, (width, height), method=Image.Resampling.BILINEAR, centering=(0.5, 0.5))

    # Default: contain (letterbox cleanly preserving aspect ratio)
    scale = min(width / float(flat.width), height / float(flat.height))
    new_w = max(1, int(round(flat.width * scale)))
    new_h = max(1, int(round(flat.height * scale)))
    resized = flat.resize((new_w, new_h), Image.Resampling.BILINEAR)
    canvas = Image.new("L", (width, height), bg_luma)
    canvas.paste(resized, ((width - new_w) // 2, (height - new_h) // 2))
    return canvas


def should_auto_invert(luma_frames: Sequence[Image.Image]) -> bool:
    """Detect light-background assets (e.g., black ink on white) so foreground becomes 1."""
    if not luma_frames:
        return False
    first = luma_frames[0]
    w, h = first.size
    px = first.load()
    border_vals: List[int] = []
    for x in range(w):
        border_vals.append(px[x, 0])
        border_vals.append(px[x, h - 1])
    for y in range(h):
        border_vals.append(px[0, y])
        border_vals.append(px[w - 1, y])
    avg_border = sum(border_vals) / max(1, len(border_vals))
    return avg_border > 165.0


def binarize_frame(
    luma_img: Image.Image,
    threshold: int,
    dither: str,
    invert: bool,
) -> Image.Image:
    work = ImageOps.invert(luma_img) if invert else luma_img
    if dither == "floyd":
        return work.convert("1", dither=Image.Dither.FLOYDSTEINBERG)

    w, h = work.size
    out = Image.new("1", (w, h), 0)
    src_px = work.load()
    dst_px = out.load()

    if dither == "bayer":
        bias_scale = 16.0
        for y in range(h):
            for x in range(w):
                bayer_offset = (BAYER_4X4[y & 3][x & 3] - 7.5) * bias_scale
                dst_px[x, y] = 1 if (src_px[x, y] + bayer_offset) >= threshold else 0
        return out

    # Crisp binary threshold (default)
    for y in range(h):
        for x in range(w):
            dst_px[x, y] = 1 if src_px[x, y] >= threshold else 0
    return out


def encode_xbm(mono_img: Image.Image) -> bytes:
    """Encode 1-bit Pillow image to U8g2 XBM format (LSB-first per byte, row-major)."""
    w, h = mono_img.size
    px = mono_img.load()
    bpr = (w + 7) // 8
    out = bytearray()
    for y in range(h):
        for bx in range(bpr):
            b = 0
            for bit in range(8):
                x = bx * 8 + bit
                if x < w and px[x, y]:
                    b |= 1 << bit
            out.append(b)
    return bytes(out)


def write_cpp_header(
    out_path: pathlib.Path,
    scenario_name: str,
    symbol: str,
    status_text: str,
    width: int,
    height: int,
    fps: int,
    one_shot: bool,
    xbm_frames: Sequence[bytes],
) -> None:
    bpr = (width + 7) // 8
    frame_bytes = bpr * height
    guard_sym = f"SENTI_CUSTOM_{symbol.upper()}_H"

    lines: List[str] = [
        f"#ifndef {guard_sym}",
        f"#define {guard_sym}",
        "",
        f"// Generated by custom-firmware/tools/video_to_mascot.py for scenario {scenario_name}",
        f"// Format: {width}x{height} 1-bit U8g2 XBM (LSB-first per byte, {frame_bytes} bytes/frame)",
        "",
        "#include <cstddef>",
        "#include <cstdint>",
        "",
        "#if defined(UNIT_TEST) || !defined(ARDUINO)",
        "#  ifndef PROGMEM",
        "#    define PROGMEM",
        "#  endif",
        "#else",
        "#  include <Arduino.h>",
        "#  include <pgmspace.h>",
        "#endif",
        "",
        f"inline constexpr uint16_t kCustomMascot_{symbol}_Width = {width};",
        f"inline constexpr uint16_t kCustomMascot_{symbol}_Height = {height};",
        f"inline constexpr uint8_t kCustomMascot_{symbol}_Fps = {fps};",
        f"inline constexpr uint8_t kCustomMascot_{symbol}_FrameCount = {len(xbm_frames)};",
        f"inline constexpr size_t kCustomMascot_{symbol}_FrameBytes = {frame_bytes};",
        f'inline constexpr const char* kCustomMascot_{symbol}_Status = "{status_text}";',
        f"inline constexpr bool kCustomMascot_{symbol}_OneShot = {'true' if one_shot else 'false'};",
        "",
    ]

    for idx, xbm in enumerate(xbm_frames):
        lines.append(f"alignas(4) inline const uint8_t kMascot_{symbol}_f{idx}[{frame_bytes}] PROGMEM = {{")
        for row_start in range(0, len(xbm), 16):
            chunk = ", ".join(f"0x{b:02X}" for b in xbm[row_start : row_start + 16])
            comma = "," if row_start + 16 < len(xbm) else ""
            lines.append(f"    {chunk}{comma}")
        lines.append("};")

    ptrs = ", ".join(f"kMascot_{symbol}_f{i}" for i in range(len(xbm_frames)))
    lines.append(
        f"inline const uint8_t* const kMascot_{symbol}_frames[{len(xbm_frames)}] PROGMEM = {{ {ptrs} }};"
    )
    lines.append("")
    lines.append(f"#endif  // {guard_sym}")
    lines.append("")

    out_path.parent.mkdir(parents=True, exist_ok=True)
    out_path.write_text("\n".join(lines), encoding="utf-8")


def write_preview_outputs(
    mono_frames: Sequence[Image.Image],
    preview_png: Optional[pathlib.Path],
    preview_gif: Optional[pathlib.Path],
    fps: int,
) -> None:
    if not mono_frames:
        return
    scale = 4
    w, h = mono_frames[0].size
    cw, ch = w * scale, h * scale

    def _colorize(mono: Image.Image) -> Image.Image:
        rgb = Image.new("RGB", (cw, ch), (7, 11, 18))
        src = mono.load()
        dst = rgb.load()
        fg = (210, 248, 255)
        for y in range(h):
            for x in range(w):
                if src[x, y]:
                    for sy in range(scale):
                        for sx in range(scale):
                            dst[x * scale + sx, y * scale + sy] = fg
        return rgb

    tiles = [_colorize(m) for m in mono_frames]

    if preview_png is not None:
        pad = 8
        cols = min(6, len(tiles))
        rows = (len(tiles) + cols - 1) // cols
        sheet = Image.new("RGB", (cols * (cw + pad) + pad, rows * (ch + pad) + pad), (12, 17, 26))
        for idx, tile in enumerate(tiles):
            r = idx // cols
            c = idx % cols
            sheet.paste(tile, (pad + c * (cw + pad), pad + r * (ch + pad)))
        preview_png.parent.mkdir(parents=True, exist_ok=True)
        sheet.save(preview_png, format="PNG")

    if preview_gif is not None:
        duration_ms = max(40, int(round(1000.0 / max(1, fps))))
        preview_gif.parent.mkdir(parents=True, exist_ok=True)
        pal_frames = [t.convert("P", palette=Image.Palette.ADAPTIVE, colors=8) for t in tiles]
        pal_frames[0].save(
            preview_gif,
            save_all=True,
            append_images=pal_frames[1:],
            duration=duration_ms,
            loop=0,
        )


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Convert MP4/GIF/PNG frames into 64x48 1-bit U8g2 XBM PROGMEM arrays."
    )
    parser.add_argument("input", type=pathlib.Path, help="Video (.mp4/.gif), image, or folder of frames")
    parser.add_argument("--scenario", default="CUSTOM_SCENARIO", help="Target scenario identifier")
    parser.add_argument("--status", default=None, help="HUD status line text (defaults to scenario)")
    parser.add_argument("--fps", type=int, default=8, help="Target animation FPS (default: 8)")
    parser.add_argument("--max-frames", type=int, default=16, help="Maximum frames to emit (default: 16)")
    parser.add_argument("--width", type=int, default=64, help="Target bitmap width (default: 64)")
    parser.add_argument("--height", type=int, default=48, help="Target bitmap height (default: 48)")
    parser.add_argument("--threshold", type=int, default=128, help="Binarization threshold 0-255 (default: 128)")
    parser.add_argument(
        "--dither",
        choices=("none", "floyd", "bayer"),
        default="none",
        help="Dithering mode (default: none for crisp pixel art)",
    )
    parser.add_argument(
        "--fit",
        choices=("contain", "cover", "stretch"),
        default="contain",
        help="Aspect-ratio resize strategy (default: contain)",
    )
    parser.add_argument("--invert", action="store_true", help="Invert pixels (black-on-white -> white-on-black)")
    parser.add_argument(
        "--auto-invert",
        action="store_true",
        help="Automatically invert when border pixels indicate a white background",
    )
    parser.add_argument("--one-shot", action="store_true", help="Set defaultOneShot=true in generated metadata")
    parser.add_argument("--ffmpeg-bin", default=None, help="Explicit path to ffmpeg executable")
    parser.add_argument("-o", "--output", type=pathlib.Path, default=None, help="Output C++ .h file path")
    parser.add_argument("--preview-png", type=pathlib.Path, default=None, help="Optional PNG contact sheet preview")
    parser.add_argument("--preview-gif", type=pathlib.Path, default=None, help="Optional animated GIF preview")
    args = parser.parse_args()

    if args.width <= 0 or args.height <= 0 or args.width % 8 != 0:
        raise SystemExit("Width must be a positive multiple of 8 and height must be positive.")
    if args.fps <= 0 or args.max_frames <= 0:
        raise SystemExit("--fps and --max-frames must be positive integers.")

    symbol = sanitize_c_symbol(args.scenario)
    scenario_upper = re.sub(r"[^A-Z0-9_]+", "_", args.scenario.strip().upper()).strip("_") or "CUSTOM_SCENARIO"
    status_text = (args.status or scenario_upper)[:20]
    out_header = args.output or pathlib.Path(f"{symbol}_mascot.h")

    raw_frames = load_input_frames(args.input, fps=args.fps, max_frames=args.max_frames, ffmpeg_bin=args.ffmpeg_bin)
    bg_luma = 255 if args.invert else 0
    luma_frames = [fit_frame(im, args.width, args.height, args.fit, bg_luma=bg_luma) for im in raw_frames]

    do_invert = args.invert or (args.auto_invert and should_auto_invert(luma_frames))
    mono_frames = [
        binarize_frame(im, threshold=args.threshold, dither=args.dither, invert=do_invert)
        for im in luma_frames
    ]
    xbm_frames = [encode_xbm(m) for m in mono_frames]

    write_cpp_header(
        out_path=out_header,
        scenario_name=scenario_upper,
        symbol=symbol,
        status_text=status_text,
        width=args.width,
        height=args.height,
        fps=args.fps,
        one_shot=args.one_shot,
        xbm_frames=xbm_frames,
    )
    write_preview_outputs(mono_frames, args.preview_png, args.preview_gif, fps=args.fps)

    bpr = (args.width + 7) // 8
    total_bytes = len(xbm_frames) * bpr * args.height
    print(
        f"Converted {len(xbm_frames)} frames ({args.width}x{args.height} @ {args.fps}fps, "
        f"{total_bytes} bytes PROGMEM) -> {out_header}"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
