#!/usr/bin/env python3
"""
BOBO-S3 (ESP32-S3-WROOM-1 N16R8) Unified 4-Tier E2E Verification Suite.

Zero third-party dependencies (Python 3.11+ stdlib only).
Covers Tiers 1-4 across E1, E2, E6, E7, pairwise cross-feature checks (Tier 3),
and PlatformIO native/firmware build & threshold orchestration (Tier 4).

Usage:
    python test/e2e_verify.py
    python test/e2e_verify.py --tiers 1,2,3,4 --skip-pio
    python test/e2e_verify.py --tiers 1,2 -v
"""

from __future__ import annotations

import argparse
import configparser
import csv
import io
import os
import pathlib
import re
import shutil
import subprocess
import sys
import unittest
from typing import Dict, List, Optional, Set, Tuple

CUSTOM_FW_DIR = pathlib.Path(__file__).resolve().parent.parent
WORKSPACE_ROOT = CUSTOM_FW_DIR

SKIP_PIO: bool = False

DRIVER_NAMES = [
    "storage",
    "display",
    "input",
    "rf24",
    "cc1101",
    "pn532",
    "ir",
    "gps",
    "usb_hid",
]

MODULE_NAMES = [
    "wifi",
    "portal",
    "ble",
    "nrf24",
    "subghz",
    "ir",
    "nfc",
    "usb_hid",
    "gps",
]

MODULE_ENABLE_FLAGS = {
    "wifi": "ENABLE_MODULE_WIFI",
    "portal": "ENABLE_MODULE_PORTAL",
    "ble": "ENABLE_MODULE_BLE",
    "nrf24": "ENABLE_MODULE_NRF24",
    "subghz": "ENABLE_MODULE_SUBGHZ",
    "ir": "ENABLE_MODULE_IR",
    "nfc": "ENABLE_MODULE_NFC",
    "usb_hid": "ENABLE_MODULE_USBHID",
    "gps": "ENABLE_MODULE_GPS",
}

NON_PIN_SUFFIXES = (
    "_BAUD",
    "_ADDR",
    "_I2C_ADDR",
    "_FREQ",
    "_HZ",
    "_KHZ",
    "_MHZ",
    "_WIDTH",
    "_HEIGHT",
    "_MS",
    "_US",
    "_TIMEOUT",
    "_COUNT",
    "_SIZE",
    "_MAX",
    "_MIN",
    "_LEN",
    "_BITS",
    "_BIT",
    "_MODE",
    "_ROTATION",
    "_BPS",
    "_KBPS",
    "_MBPS",
    "_VERSION",
    "_ENABLED",
    "_DISABLE",
    "_CHANNEL",
    "_CHANNELS",
    "_PORT",
    "_NUM",
    "_TYPE",
    "_INTERVAL",
    "_DELAY",
    "_BYTES",
)

NON_PIN_PREFIXES = (
    "ENABLE_",
    "USE_",
    "HAS_",
    "IS_",
    "DISABLE_",
    "CONFIG_",
    "MAX_",
    "MIN_",
    "DEFAULT_",
    "LOG_",
    "DEBUG_",
    "WIFI_",
    "BLE_",
    "WEB_",
    "SERIAL_BAUD",
    "GPS_BAUD",
)

PIN_INDICATOR_TOKENS = (
    "PIN",
    "GPIO",
    "MOSI",
    "MISO",
    "SCK",
    "SCLK",
    "CLK",
    "CS",
    "CSN",
    "CE",
    "SS",
    "DC",
    "RS",
    "RST",
    "RESET",
    "BL",
    "BACKLIGHT",
    "SDA",
    "SCL",
    "TX",
    "RX",
    "GDO",
    "IRQ",
    "INT",
    "BUSY",
    "BTN",
    "KEY",
    "ENC",
    "LED",
    "RGB",
    "ADC",
    "BAT",
    "BATT",
    "TOUCH",
    "PWM",
    "BUZZ",
)


def strip_c_comments(text: str) -> str:
    """Remove C/C++ /* ... */ block comments and // line comments, preserving line count."""
    pattern = re.compile(
        r'("(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\')|(/\*[\s\S]*?\*/|//[^\r\n]*)',
        re.MULTILINE,
    )

    def _repl(match: re.Match[str]) -> str:
        if match.group(1) is not None:
            return match.group(1)
        comment = match.group(2)
        return "\n" * comment.count("\n")

    return pattern.sub(_repl, text)


def parse_pio_size(val: str) -> int:
    """Parse ESP-IDF partition offset/size strings (hex, decimal, K, M)."""
    s = val.strip().upper()
    if s.startswith("0X"):
        return int(s, 16)
    if s.endswith("K"):
        return int(s[:-1].strip(), 0) * 1024
    if s.endswith("M"):
        return int(s[:-1].strip(), 0) * 1024 * 1024
    return int(s, 0)


def find_pio_executable() -> str:
    """Locate the PlatformIO CLI executable."""
    which_pio = shutil.which("pio")
    if which_pio:
        return which_pio
    which_platformio = shutil.which("platformio")
    if which_platformio:
        return which_platformio
    py_dir = pathlib.Path(sys.executable).resolve().parent
    for candidate in (
        py_dir / "Scripts" / "pio.exe",
        py_dir / "Scripts" / "pio",
        py_dir / "pio.exe",
        py_dir / "pio",
    ):
        if candidate.is_file():
            return str(candidate)
    return "pio"


def discover_nested_git_repos(parent: pathlib.Path) -> List[pathlib.Path]:
    """Find all nested git repository directories under parent."""
    if not parent.is_dir():
        return []
    repos: List[pathlib.Path] = []
    for root, dirs, _files in os.walk(parent):
        root_path = pathlib.Path(root)
        if ".git" in dirs:
            repos.append(root_path)
            dirs[:] = []  # Do not descend inside a git repository
    return sorted(repos)


def extract_pin_definitions(pins_text: str) -> Tuple[Dict[str, int], Dict[str, str]]:
    """
    Parse pin definitions from include/pins.h after stripping comments.

    Returns:
        (literal_pins, alias_pins) where:
        - literal_pins maps macro/constant name -> integer GPIO (-1 or int)
        - alias_pins maps macro/constant name -> referenced macro name
    """
    cleaned = strip_c_comments(pins_text)
    literal_pins: Dict[str, int] = {}
    alias_pins: Dict[str, str] = {}

    define_re = re.compile(
        r"^\s*#\s*define\s+([A-Za-z_][A-Za-z0-9_]*)(?!\s*\()\s+(.+?)\s*$",
        re.MULTILINE,
    )
    constexpr_re = re.compile(
        r"^\s*(?:static\s+)?constexpr\s+(?:const\s+)?"
        r"(?:int8_t|uint8_t|int16_t|int|gpio_num_t)\s+"
        r"([A-Za-z_][A-Za-z0-9_]*)\s*=\s*([^;]+);",
        re.MULTILINE,
    )

    candidates: List[Tuple[str, str]] = []
    for m in define_re.finditer(cleaned):
        candidates.append((m.group(1), m.group(2).strip()))
    for m in constexpr_re.finditer(cleaned):
        candidates.append((m.group(1), m.group(2).strip()))

    for name, raw_val in candidates:
        upper_name = name.upper()
        if upper_name.endswith("_H") or upper_name.endswith("_HPP"):
            continue
        if any(upper_name.startswith(p) for p in NON_PIN_PREFIXES):
            continue
        if any(upper_name.endswith(s) for s in NON_PIN_SUFFIXES):
            continue

        val = raw_val.strip()
        while val.startswith("(") and val.endswith(")"):
            inner = val[1:-1].strip()
            if inner.count("(") == inner.count(")"):
                val = inner
            else:
                break

        # Strip C++ casts such as static_cast<int8_t>(4) or (int8_t)4
        val = re.sub(r"^(?:static_cast|reinterpret_cast)<[^>]+>\((.+)\)$", r"\1", val).strip()
        val = re.sub(r"^\([A-Za-z_][A-Za-z0-9_\s\*]*\)\s*", "", val).strip()
        val = re.sub(r"^GPIO_NUM_(\d+)$", r"\1", val)

        # Ignore hex values (I2C addresses, bitmasks) unless explicitly named PIN/GPIO
        if re.fullmatch(r"0[xX][0-9A-Fa-f]+", val):
            if "PIN" not in upper_name and "GPIO" not in upper_name:
                continue
            literal_pins[name] = int(val, 16)
            continue

        if re.fullmatch(r"[+-]?\d+", val):
            num = int(val, 10)
            # Filter out obvious non-pin numbers like 9600/115200/240/320 if name has no PIN indicator
            has_pin_tok = any(tok in upper_name for tok in PIN_INDICATOR_TOKENS)
            if not has_pin_tok and (num > 48 or num < -1):
                continue
            literal_pins[name] = num
        elif re.fullmatch(r"[A-Za-z_][A-Za-z0-9_]*", val):
            if val in ("true", "false", "nullptr", "NULL"):
                continue
            alias_pins[name] = val

    return literal_pins, alias_pins


def resolve_pin_value(
    name: str, literal_pins: Dict[str, int], alias_pins: Dict[str, str]
) -> Optional[int]:
    """Resolve a pin name through aliases to its integer GPIO value."""
    seen: Set[str] = set()
    cur = name
    while cur not in literal_pins:
        if cur in seen or cur not in alias_pins:
            return None
        seen.add(cur)
        cur = alias_pins[cur]
    return literal_pins[cur]


class BaseE2ETest(unittest.TestCase):
    """Shared opaque-box helpers failing via AssertionError on missing deliverables."""

    def require_file(self, path: pathlib.Path, label: str) -> str:
        self.assertTrue(path.is_file(), f"Missing required {label}: {path}")
        return path.read_text(encoding="utf-8", errors="replace")

    def require_dir(self, path: pathlib.Path, label: str) -> pathlib.Path:
        self.assertTrue(path.is_dir(), f"Missing required directory ({label}): {path}")
        return path

    def parse_platformio_ini(
        self,
    ) -> Tuple[configparser.ConfigParser, Dict[str, Dict[str, str]]]:
        ini_path = CUSTOM_FW_DIR / "platformio.ini"
        content = self.require_file(ini_path, "platformio.ini")
        cp = configparser.ConfigParser(
            interpolation=None,
            strict=False,
            comment_prefixes=(";", "#"),
            inline_comment_prefixes=(";",),
        )
        try:
            cp.read_string(content)
        except configparser.Error as exc:
            self.fail(f"Failed to parse platformio.ini: {exc}")

        raw_sections: Dict[str, Dict[str, str]] = {
            sec: dict(cp.items(sec)) for sec in cp.sections()
        }

        def resolve_section(sec_name: str, visited: Optional[Set[str]] = None) -> Dict[str, str]:
            if visited is None:
                visited = set()
            if sec_name in visited or sec_name not in raw_sections:
                return {}
            visited.add(sec_name)

            merged: Dict[str, str] = {}
            if sec_name.startswith("env:") and "env" in raw_sections:
                merged.update(raw_sections["env"])

            sec_data = raw_sections[sec_name]
            if "extends" in sec_data:
                for base in re.split(r"[\s,]+", sec_data["extends"].strip()):
                    if base:
                        merged.update(resolve_section(base, visited))

            for k, v in sec_data.items():
                merged[k] = v

            # Resolve ${section.option} substitutions iteratively
            ref_re = re.compile(r"\$\{([A-Za-z0-9_:-]+)\.([A-Za-z0-9_.-]+)\}")
            for _ in range(5):
                changed = False
                for k, v in list(merged.items()):
                    def _sub(m: re.Match[str]) -> str:
                        nonlocal changed
                        target_sec, target_key = m.group(1), m.group(2).lower()
                        if target_sec in raw_sections and target_key in raw_sections[target_sec]:
                            changed = True
                            return raw_sections[target_sec][target_key]
                        if target_sec == "env" and "env" in raw_sections and target_key in raw_sections["env"]:
                            changed = True
                            return raw_sections["env"][target_key]
                        return m.group(0)

                    merged[k] = ref_re.sub(_sub, v)
                if not changed:
                    break

            return merged

        resolved = {sec: resolve_section(sec) for sec in cp.sections()}
        return cp, resolved

    def parse_partitions_csv(self) -> List[Dict[str, object]]:
        csv_path = CUSTOM_FW_DIR / "partitions.csv"
        content = self.require_file(csv_path, "partitions.csv")
        rows: List[Dict[str, object]] = []
        next_offset = 0x9000

        for line_no, raw_line in enumerate(content.splitlines(), start=1):
            stripped = raw_line.strip()
            if not stripped or stripped.startswith("#"):
                continue
            reader = csv.reader(io.StringIO(stripped))
            cols = [c.strip() for c in next(reader)]
            self.assertGreaterEqual(
                len(cols),
                5,
                f"partitions.csv line {line_no} must have at least 5 CSV fields: {raw_line}",
            )
            name, ptype, subtype, offset_str, size_str = cols[:5]
            flags = cols[5] if len(cols) > 5 else ""

            try:
                size = parse_pio_size(size_str)
            except ValueError as exc:
                self.fail(f"Invalid partition size at line {line_no} ({size_str}): {exc}")

            if offset_str:
                try:
                    offset = parse_pio_size(offset_str)
                except ValueError as exc:
                    self.fail(f"Invalid partition offset at line {line_no} ({offset_str}): {exc}")
            else:
                align = 0x10000 if ptype.lower() in ("app", "0", "0x00") else 0x1000
                offset = ((next_offset + align - 1) // align) * align

            next_offset = offset + size
            rows.append(
                {
                    "line": line_no,
                    "name": name,
                    "type": ptype.lower(),
                    "subtype": subtype.lower(),
                    "offset": offset,
                    "size": size,
                    "flags": flags,
                }
            )

        self.assertGreater(len(rows), 0, "partitions.csv contains no partition entries")
        return rows

    def list_custom_source_files(self) -> List[pathlib.Path]:
        files: List[pathlib.Path] = []
        for sub in ("include", "src"):
            root = CUSTOM_FW_DIR / sub
            if root.is_dir():
                for p in sorted(root.rglob("*")):
                    if p.is_file() and p.suffix.lower() in (".h", ".hpp", ".c", ".cpp"):
                        files.append(p)
        return files


# ==============================================================================
# TIER 1 — Normal / Positive Contract Verification (22 tests)
# ==============================================================================


class Tier1ConfigTests(BaseE2ETest):
    TIER = 1
    AREA = "E1"

    def test_e1_t1_platformio_ini_present_and_envs(self) -> None:
        cp, _ = self.parse_platformio_ini()
        self.assertIn("env:esp32s3_n16r8", cp.sections(), "Missing [env:esp32s3_n16r8] in platformio.ini")
        self.assertIn("env:native", cp.sections(), "Missing [env:native] in platformio.ini")

    def test_e1_t1_esp32s3_board_memory_flash_fs(self) -> None:
        _, resolved = self.parse_platformio_ini()
        self.assertIn("env:esp32s3_n16r8", resolved, "Missing [env:esp32s3_n16r8]")
        env = resolved["env:esp32s3_n16r8"]

        self.assertEqual(env.get("board", "").strip(), "esp32-s3-devkitc-1")
        self.assertEqual(env.get("board_build.arduino.memory_type", "").strip(), "qio_opi")
        self.assertEqual(env.get("board_build.flash_mode", "").strip(), "qio")

        flash_size = (
            env.get("board_upload.flash_size", "") or env.get("board_build.flash_size", "")
        ).strip().upper()
        self.assertEqual(flash_size, "16MB", f"Expected 16MB flash_size, got '{flash_size}'")

        max_size = env.get("board_upload.maximum_size", "").strip()
        if max_size:
            self.assertEqual(max_size, "16777216", f"Expected maximum_size=16777216, got '{max_size}'")

        self.assertEqual(env.get("board_build.filesystem", "").strip().lower(), "littlefs")
        self.assertEqual(env.get("board_build.partitions", "").strip(), "partitions.csv")

    def test_e1_t1_usb_and_psram_build_flags(self) -> None:
        _, resolved = self.parse_platformio_ini()
        self.assertIn("env:esp32s3_n16r8", resolved, "Missing [env:esp32s3_n16r8]")
        flags_raw = resolved["env:esp32s3_n16r8"].get("build_flags", "")
        self.assertRegex(flags_raw, r"-DBOARD_HAS_PSRAM(?:=1)?\b", "Missing -DBOARD_HAS_PSRAM")
        self.assertRegex(flags_raw, r"-DARDUINO_USB_MODE=1\b", "Missing -DARDUINO_USB_MODE=1")
        self.assertRegex(flags_raw, r"-DARDUINO_USB_CDC_ON_BOOT=1\b", "Missing -DARDUINO_USB_CDC_ON_BOOT=1")

    def test_e1_t1_pinned_lib_deps(self) -> None:
        _, resolved = self.parse_platformio_ini()
        self.assertIn("env:esp32s3_n16r8", resolved, "Missing [env:esp32s3_n16r8]")
        deps_raw = resolved["env:esp32s3_n16r8"].get("lib_deps", "")
        entries = [line.strip() for line in deps_raw.splitlines() if line.strip()]
        self.assertGreater(len(entries), 0, "lib_deps in [env:esp32s3_n16r8] must not be empty")

        pinned_re = re.compile(r"(@|==|#[0-9A-Za-z._/-]+|file://|symlink://)")
        for dep in entries:
            self.assertRegex(
                dep,
                pinned_re,
                f"Unpinned library dependency '{dep}' — must pin with @version, ==, #ref, or file://",
            )

    def test_e1_t1_native_env_configured(self) -> None:
        _, resolved = self.parse_platformio_ini()
        self.assertIn("env:native", resolved, "Missing [env:native]")
        env = resolved["env:native"]
        self.assertRegex(env.get("platform", "").strip(), r"^native(?:@.*)?$", "Expected platform = native")
        tf = env.get("test_framework", "unity").strip().lower()
        self.assertEqual(tf, "unity", f"Expected Unity test_framework in [env:native], got '{tf}'")
        flags = env.get("build_flags", "")
        self.assertRegex(flags, r"-std=(?:gnu\+\+17|c\+\+17)", "Expected C++17 (-std=gnu++17 or -std=c++17)")

    def test_e1_t1_partitions_csv_structure(self) -> None:
        rows = self.parse_partitions_csv()
        by_sub = {(str(r["type"]), str(r["subtype"])): r for r in rows}
        for ptype, sub in (("data", "nvs"), ("data", "ota"), ("app", "ota_0"), ("app", "ota_1")):
            self.assertIn(
                (ptype, sub),
                by_sub,
                f"Missing required partition ({ptype}/{sub}) in partitions.csv",
            )

        fs_rows = [
            r
            for r in rows
            if r["type"] == "data" and r["subtype"] in ("spiffs", "littlefs")
        ]
        self.assertGreaterEqual(len(fs_rows), 1, "Missing LittleFS/SPIFFS data partition in partitions.csv")


class Tier1PinGuardrailTests(BaseE2ETest):
    TIER = 1
    AREA = "E2"

    def _load_pins(self) -> Tuple[str, Dict[str, int], Dict[str, str]]:
        content = self.require_file(CUSTOM_FW_DIR / "include" / "pins.h", "include/pins.h")
        literals, aliases = extract_pin_definitions(content)
        self.assertGreater(len(literals), 0, "No GPIO literal definitions found in include/pins.h")
        return content, literals, aliases

    def test_e2_t1_pins_header_exists_with_core_buses(self) -> None:
        _, literals, aliases = self._load_pins()
        all_names = set(literals.keys()) | set(aliases.keys())
        upper_joined = " ".join(sorted(all_names)).upper()
        for expected_tok in ("MOSI", "MISO", "SCK", "SDA", "SCL", "TX", "RX", "IR", "LED", "ADC"):
            self.assertIn(
                expected_tok,
                upper_joined,
                f"include/pins.h missing core bus/peripheral signal token '{expected_tok}'",
            )

    def test_e2_t1_no_internal_flash_gpios_26_32(self) -> None:
        _, literals, _ = self._load_pins()
        forbidden = set(range(26, 33))
        bad = {k: v for k, v in literals.items() if v in forbidden}
        self.assertEqual(bad, {}, f"Internal SPI Flash GPIOs 26-32 assigned in pins.h: {bad}")

    def test_e2_t1_no_opi_psram_gpios_35_37(self) -> None:
        _, literals, _ = self._load_pins()
        forbidden = {35, 36, 37}
        bad = {k: v for k, v in literals.items() if v in forbidden}
        self.assertEqual(bad, {}, f"Octal OPI PSRAM GPIOs 35-37 assigned in pins.h: {bad}")

    def test_e2_t1_no_usb_or_adjacent_gpios_19_20_33_34(self) -> None:
        _, literals, _ = self._load_pins()
        forbidden = {19, 20, 33, 34}
        bad = {k: v for k, v in literals.items() if v in forbidden}
        self.assertEqual(bad, {}, f"Native USB (19-20) or PSRAM-adjacent (33-34) GPIOs assigned: {bad}")

    def test_e2_t1_no_duplicate_literal_pin_assignments(self) -> None:
        _, literals, _ = self._load_pins()
        seen: Dict[int, List[str]] = {}
        for name, gpio in literals.items():
            if gpio < 0:
                continue
            seen.setdefault(gpio, []).append(name)
        dups = {gpio: names for gpio, names in seen.items() if len(names) > 1}
        self.assertEqual(dups, {}, f"Duplicate literal GPIO assignments in include/pins.h: {dups}")


class Tier1ModuleContractTests(BaseE2ETest):
    TIER = 1
    AREA = "E6"

    def test_e6_t1_all_9_drivers_present(self) -> None:
        for drv in DRIVER_NAMES:
            hdr = CUSTOM_FW_DIR / "include" / "drivers" / f"{drv}_driver.h"
            src = CUSTOM_FW_DIR / "src" / "drivers" / f"{drv}_driver.cpp"
            self.assertGreater(len(self.require_file(hdr, f"driver header {drv}").strip()), 0)
            self.assertGreater(len(self.require_file(src, f"driver source {drv}").strip()), 0)

    def test_e6_t1_all_9_modules_present(self) -> None:
        for mod in MODULE_NAMES:
            hdr = CUSTOM_FW_DIR / "include" / "modules" / f"{mod}_module.h"
            src = CUSTOM_FW_DIR / "src" / "modules" / f"{mod}_module.cpp"
            self.assertGreater(len(self.require_file(hdr, f"module header {mod}").strip()), 0)
            self.assertGreater(len(self.require_file(src, f"module source {mod}").strip()), 0)

    def test_e6_t1_drivers_implement_init_update_status(self) -> None:
        for drv in DRIVER_NAMES:
            hdr = self.require_file(
                CUSTOM_FW_DIR / "include" / "drivers" / f"{drv}_driver.h",
                f"driver header {drv}",
            )
            src = self.require_file(
                CUSTOM_FW_DIR / "src" / "drivers" / f"{drv}_driver.cpp",
                f"driver source {drv}",
            )
            combined = strip_c_comments(hdr + "\n" + src)
            for method in ("init(", "update(", "status("):
                self.assertIn(method, hdr, f"{drv}_driver.h missing declaration '{method}'")
                self.assertIn(method, combined, f"{drv}_driver missing implementation '{method}'")

    def test_e6_t1_modules_implement_imodule_contract(self) -> None:
        iface = self.require_file(
            CUSTOM_FW_DIR / "include" / "module_interface.h",
            "include/module_interface.h",
        )
        for req_sym in ("IModule", "init(", "update(", "status(", "isEnabled(", "setEnabled(", "isConnected("):
            self.assertIn(req_sym, iface, f"module_interface.h missing '{req_sym}'")

        for mod in MODULE_NAMES:
            hdr = self.require_file(
                CUSTOM_FW_DIR / "include" / "modules" / f"{mod}_module.h",
                f"module header {mod}",
            )
            src = self.require_file(
                CUSTOM_FW_DIR / "src" / "modules" / f"{mod}_module.cpp",
                f"module source {mod}",
            )
            self.assertIn("IModule", hdr, f"{mod}_module.h must inherit IModule")
            for method in ("init(", "update(", "status("):
                self.assertIn(method, hdr, f"{mod}_module.h missing '{method}'")
                self.assertIn(method, src, f"{mod}_module.cpp missing '{method}'")

    def test_e6_t1_compile_time_enable_module_guards(self) -> None:
        cfg_h = self.require_file(CUSTOM_FW_DIR / "include" / "config.h", "include/config.h")
        for mod, flag in MODULE_ENABLE_FLAGS.items():
            self.assertRegex(
                cfg_h,
                rf"#\s*define\s+{re.escape(flag)}\b",
                f"include/config.h missing compile-time guard '{flag}'",
            )
            hdr = self.require_file(
                CUSTOM_FW_DIR / "include" / "modules" / f"{mod}_module.h",
                f"module header {mod}",
            )
            src = self.require_file(
                CUSTOM_FW_DIR / "src" / "modules" / f"{mod}_module.cpp",
                f"module source {mod}",
            )
            guard_re = re.compile(rf"#\s*if(?:def)?\s+.*\b{re.escape(flag)}\b")
            self.assertRegex(
                hdr + "\n" + src,
                guard_re,
                f"{mod}_module (.h/.cpp) does not gate code with '#if {flag}'",
            )

    def test_e6_t1_boot_diagnostics_banner_present(self) -> None:
        boot_h = self.require_file(
            CUSTOM_FW_DIR / "include" / "boot_diagnostics.h",
            "include/boot_diagnostics.h",
        )
        boot_cpp = self.require_file(
            CUSTOM_FW_DIR / "src" / "core" / "boot_diagnostics.cpp",
            "src/core/boot_diagnostics.cpp",
        )
        main_cpp = self.require_file(CUSTOM_FW_DIR / "src" / "main.cpp", "src/main.cpp")
        combined = (boot_h + "\n" + boot_cpp + "\n" + main_cpp).lower()
        self.assertIn("getchipmodel", combined, "Boot diagnostics missing chip model reporting")
        self.assertIn("getcpufreqmhz", combined, "Boot diagnostics missing CPU frequency reporting")
        self.assertIn("getflashchipsize", combined, "Boot diagnostics missing Flash size reporting")
        self.assertIn("psram", combined, "Boot diagnostics missing OPI PSRAM size/free reporting")


class Tier1WorkspaceDocTests(BaseE2ETest):
    TIER = 1
    AREA = "E7"

    def _assert_repos_clean(self, root_dir: pathlib.Path, label: str) -> None:
        repos = discover_nested_git_repos(root_dir)
        self.assertGreater(len(repos), 0, f"No git repos discovered under {label}: {root_dir}")
        dirty: List[str] = []
        for repo in repos:
            proc = subprocess.run(
                ["git", "-C", str(repo), "status", "--porcelain"],
                capture_output=True,
                text=True,
                timeout=30,
            )
            self.assertEqual(proc.returncode, 0, f"git status failed for {repo}: {proc.stderr}")
            if proc.stdout.strip():
                dirty.append(f"{repo.relative_to(WORKSPACE_ROOT)}: {proc.stdout.strip()}")
        self.assertEqual(dirty, [], f"Read-only {label} repositories modified: {dirty}")

    def test_e7_t1_reference_repos_clean(self) -> None:
        self._assert_repos_clean(WORKSPACE_ROOT / "reference", "reference")

    def test_e7_t1_vendor_and_data_repos_clean(self) -> None:
        self._assert_repos_clean(WORKSPACE_ROOT / "vendor", "vendor")
        self._assert_repos_clean(WORKSPACE_ROOT / "data", "data")

    def test_e7_t1_root_project_layout_clean(self) -> None:
        self.assertFalse(
            (WORKSPACE_ROOT / "custom-firmware").exists(),
            "Legacy custom-firmware/ wrapper directory must be removed",
        )
        for rel in ("platformio.ini", "partitions.csv", "README.md", "fs/webui/index.html"):
            self.require_file(WORKSPACE_ROOT / rel, rel)

    def test_e7_t1_analysis_report_required_sections(self) -> None:
        doc = self.require_file(CUSTOM_FW_DIR / "ANALYSIS_REPORT.md", "ANALYSIS_REPORT.md")
        low = doc.lower()
        self.assertGreater(len(doc.strip()), 500, "ANALYSIS_REPORT.md appears too short/incomplete")
        for kw in ("bobo-s3", "n16r8", "conflict", "port", "rewrite"):
            self.assertIn(kw, low, f"ANALYSIS_REPORT.md missing required topic '{kw}'")
        self.assertRegex(low, r"workspace|inventory|map", "ANALYSIS_REPORT.md missing workspace inventory")

    def test_e7_t1_readme_required_sections(self) -> None:
        doc = self.require_file(CUSTOM_FW_DIR / "README.md", "README.md")
        low = doc.lower()
        self.assertGreater(len(doc.strip()), 500, "README.md appears too short/incomplete")
        for kw in ("architecture", "pinout", "web ui", "pio run", "upload", "uploadfs", "serial"):
            self.assertIn(kw, low, f"README.md missing required section/topic '{kw}'")


# ==============================================================================
# TIER 2 — Boundary, Negative & Adversarial Static Checks (20 tests)
# ==============================================================================


class Tier2ConfigBoundaryTests(BaseE2ETest):
    TIER = 2
    AREA = "E1"

    def test_e1_t2_partitions_within_16mb_non_overlapping_aligned(self) -> None:
        rows = self.parse_partitions_csv()
        flash_limit = 16777216
        intervals: List[Tuple[int, int, str]] = []
        for r in rows:
            off = int(r["offset"])  # type: ignore[arg-type]
            sz = int(r["size"])  # type: ignore[arg-type]
            name = str(r["name"])
            self.assertGreater(sz, 0, f"Partition '{name}' has non-positive size")
            self.assertLessEqual(
                off + sz,
                flash_limit,
                f"Partition '{name}' ({off:#x}+{sz:#x}) exceeds 16 MB ({flash_limit:#x})",
            )
            if r["type"] == "app":
                self.assertEqual(off % 0x10000, 0, f"App partition '{name}' offset {off:#x} not 64KB aligned")
            if r["subtype"] == "nvs":
                self.assertGreaterEqual(sz, 0x4000, "nvs partition smaller than 0x4000")
            if r["subtype"] == "ota":
                self.assertEqual(sz, 0x2000, "otadata partition must be exactly 0x2000")
            intervals.append((off, off + sz, name))

        intervals.sort()
        for i in range(len(intervals) - 1):
            a_start, a_end, a_name = intervals[i]
            b_start, _b_end, b_name = intervals[i + 1]
            self.assertLessEqual(
                a_end,
                b_start,
                f"Partition overlap: '{a_name}' ends at {a_end:#x} > '{b_name}' start {b_start:#x}",
            )

    def test_e1_t2_dual_ota_slots_equal_and_sized(self) -> None:
        rows = self.parse_partitions_csv()
        by_sub = {(str(r["type"]), str(r["subtype"])): r for r in rows}
        self.assertIn(("app", "ota_0"), by_sub, "Missing app/ota_0 partition")
        self.assertIn(("app", "ota_1"), by_sub, "Missing app/ota_1 partition")
        self.assertNotIn(("app", "factory"), by_sub, "Dual-OTA layout should not include a factory partition")
        s0 = int(by_sub[("app", "ota_0")]["size"])  # type: ignore[arg-type]
        s1 = int(by_sub[("app", "ota_1")]["size"])  # type: ignore[arg-type]
        self.assertEqual(s0, s1, f"ota_0 ({s0:#x}) and ota_1 ({s1:#x}) sizes must match")
        self.assertGreaterEqual(s0, 0x180000, f"OTA slot size {s0:#x} too small (< 1.5 MB)")

    def test_e1_t2_no_legacy_spiffs_or_classic_bt(self) -> None:
        ini = self.require_file(CUSTOM_FW_DIR / "platformio.ini", "platformio.ini")
        _, resolved = self.parse_platformio_ini()
        env = resolved.get("env:esp32s3_n16r8", {})
        self.assertNotEqual(env.get("board_build.filesystem", "").strip().lower(), "spiffs")
        self.assertNotIn("CONFIG_BT_CLASSIC_ENABLED", ini)
        unflags = env.get("build_unflags", "")
        self.assertNotIn("BOARD_HAS_PSRAM", unflags)
        self.assertNotIn("ARDUINO_USB_MODE", unflags)

    def test_e1_t2_no_wrong_flash_size_or_memory_type(self) -> None:
        _, resolved = self.parse_platformio_ini()
        self.assertIn("env:esp32s3_n16r8", resolved)
        env = resolved["env:esp32s3_n16r8"]
        mem = env.get("board_build.arduino.memory_type", "").strip().lower()
        self.assertNotIn(mem, ("qio_qspi", "dio_qspi", "opi_qspi", ""))
        fsize = (env.get("board_upload.flash_size", "") or env.get("board_build.flash_size", "")).upper()
        self.assertNotEqual(fsize, "8MB")
        self.assertNotEqual(env.get("board_upload.maximum_size", ""), "8388608")

    def test_e1_t2_native_env_isolates_hw_sources(self) -> None:
        _, resolved = self.parse_platformio_ini()
        self.assertIn("env:native", resolved)
        env = resolved["env:native"]
        has_isolation = any(k in env for k in ("build_src_filter", "src_filter", "test_filter", "lib_ignore"))
        self.assertTrue(
            has_isolation,
            "[env:native] must specify build_src_filter / test_filter / lib_ignore to isolate ESP32 HW sources",
        )


class Tier2PinBoundaryTests(BaseE2ETest):
    TIER = 2
    AREA = "E2"

    def _load_pins(self) -> Tuple[Dict[str, int], Dict[str, str]]:
        content = self.require_file(CUSTOM_FW_DIR / "include" / "pins.h", "include/pins.h")
        literals, aliases = extract_pin_definitions(content)
        self.assertGreater(len(literals), 0, "No literal pins parsed from include/pins.h")
        return literals, aliases

    def test_e2_t2_strapping_3_45_46_unassigned(self) -> None:
        literals, _ = self._load_pins()
        bad = {k: v for k, v in literals.items() if v in (3, 45, 46)}
        self.assertEqual(bad, {}, f"Unsafe strapping pins {{3, 45, 46}} assigned in pins.h: {bad}")

    def test_e2_t2_gpio0_only_safe_input_button(self) -> None:
        literals, _ = self._load_pins()
        gpio0_names = [k for k, v in literals.items() if v == 0]
        for name in gpio0_names:
            up = name.upper()
            self.assertRegex(
                up,
                r"(BTN|BOOT|KEY|INPUT)",
                f"GPIO 0 assigned to non-button signal '{name}'",
            )
            self.assertNotRegex(
                up,
                r"(CS|MOSI|MISO|SCK|SDA|SCL|TX|LED|OUT|PWM|RST)",
                f"GPIO 0 must not be assigned to active output/bus signal '{name}'",
            )

    def test_e2_t2_pin_bounds_and_non_bonded_22_25(self) -> None:
        literals, _ = self._load_pins()
        non_bonded = {22, 23, 24, 25}
        for name, gpio in literals.items():
            self.assertTrue(
                gpio == -1 or (0 <= gpio <= 48),
                f"Pin '{name}'={gpio} out of ESP32-S3 valid range (-1 or 0..48)",
            )
            self.assertNotIn(gpio, non_bonded, f"Pin '{name}'={gpio} is non-bonded on ESP32-S3 (22-25)")

    def test_e2_t2_battery_adc_on_adc1_only(self) -> None:
        literals, _ = self._load_pins()
        adc_pins = {k: v for k, v in literals.items() if "ADC" in k.upper() or "BAT" in k.upper()}
        for name, gpio in adc_pins.items():
            if gpio == -1:
                continue
            self.assertTrue(
                1 <= gpio <= 10,
                f"ADC/battery pin '{name}'={gpio} must use ADC1 (GPIO 1-10) to avoid Wi-Fi ADC2 conflict",
            )

    def test_e2_t2_pin_guardrails_contract_present(self) -> None:
        hdr = self.require_file(CUSTOM_FW_DIR / "include" / "pin_guardrails.h", "include/pin_guardrails.h")
        src = self.require_file(CUSTOM_FW_DIR / "src" / "core" / "pin_guardrails.cpp", "src/core/pin_guardrails.cpp")
        combined = hdr + "\n" + src
        for sym in ("PinGuardrails", "validatePin", "validateConfig", "26", "32", "35", "37", "19", "20", "45", "46"):
            self.assertIn(sym, combined, f"PinGuardrails missing expected contract/range token '{sym}'")


class Tier2CodeDisciplineTests(BaseE2ETest):
    TIER = 2
    AREA = "E6"

    def test_e6_t2_zero_stubs_todos_placeholders(self) -> None:
        files = self.list_custom_source_files()
        self.assertGreater(len(files), 0, "No source/header files found under include/ or src/")
        bad_re = re.compile(r"\b(TODO|FIXME|XXX|STUB|PLACEHOLDER)\b|not\s+implemented", re.IGNORECASE)
        hits: List[str] = []
        for p in files:
            txt = p.read_text(encoding="utf-8", errors="replace")
            for idx, line in enumerate(txt.splitlines(), start=1):
                if bad_re.search(line):
                    hits.append(f"{p.relative_to(CUSTOM_FW_DIR)}:{idx}: {line.strip()[:80]}")
        self.assertEqual(hits, [], f"Found stub/TODO/placeholder markers: {hits[:10]}")

    def test_e6_t2_no_blocking_delay_or_unbounded_loops(self) -> None:
        files = [p for p in self.list_custom_source_files() if p.suffix.lower() in (".c", ".cpp")]
        self.assertGreater(len(files), 0, "No C/C++ implementation files found under src/")
        long_delay_re = re.compile(r"\bdelay\s*\(\s*(\d{2,})\s*\)")
        update_fn_re = re.compile(r"::\s*update\s*\([^)]*\)\s*\{")
        inf_loop_re = re.compile(r"\b(?:for\s*\(\s*;\s*;\s*\)|while\s*\(\s*(?:true|1)\s*\))")

        violations: List[str] = []
        for p in files:
            rel = p.relative_to(CUSTOM_FW_DIR).as_posix()
            raw = p.read_text(encoding="utf-8", errors="replace")
            cleaned = strip_c_comments(raw)

            for m in long_delay_re.finditer(cleaned):
                ms = int(m.group(1))
                if ms >= 20:
                    violations.append(f"{rel}: blocking delay({ms})")

            for m in update_fn_re.finditer(cleaned):
                # Scan balanced braces of update() body
                depth = 1
                pos = m.end()
                while pos < len(cleaned) and depth > 0:
                    if cleaned[pos] == "{":
                        depth += 1
                    elif cleaned[pos] == "}":
                        depth -= 1
                    pos += 1
                body = cleaned[m.end() : pos]
                if re.search(r"\bdelay\s*\(", body):
                    violations.append(f"{rel}: delay() inside update()")

            if rel.startswith("src/modules/") or rel.startswith("src/drivers/") or rel.startswith("src/ui/"):
                for m in inf_loop_re.finditer(cleaned):
                    snippet = cleaned[m.end() : m.end() + 400]
                    if "vTaskDelay" not in snippet and "break" not in snippet and "return" not in snippet:
                        violations.append(f"{rel}: unbounded loop without vTaskDelay/break/return")

        self.assertEqual(violations, [], f"Non-blocking discipline violations: {violations[:10]}")

    def test_e6_t2_no_deprecated_v2_or_classic_bt(self) -> None:
        files = self.list_custom_source_files()
        self.assertGreater(len(files), 0, "No C/C++ files found under include/ or src/")
        banned_re = re.compile(
            r"\b(BluetoothSerial|esp_bt_gap|esp_spp|ledcSetup|ledcAttachPin|system_event_t|SPIFFS\.begin)\b"
        )
        hits: List[str] = []
        for p in files:
            cleaned = strip_c_comments(p.read_text(encoding="utf-8", errors="replace"))
            m = banned_re.search(cleaned)
            if m:
                hits.append(f"{p.relative_to(CUSTOM_FW_DIR)}: {m.group(1)}")
        self.assertEqual(hits, [], f"Deprecated Arduino-ESP32 v2 or Classic BT APIs found: {hits}")

    def test_e6_t2_psram_null_check_and_bus_mutex(self) -> None:
        psram_h = self.require_file(CUSTOM_FW_DIR / "include" / "psram_allocator.h", "include/psram_allocator.h")
        psram_cpp = self.require_file(
            CUSTOM_FW_DIR / "src" / "core" / "psram_allocator.cpp",
            "src/core/psram_allocator.cpp",
        )
        psram_all = psram_h + "\n" + psram_cpp
        self.assertTrue("nullptr" in psram_all or "NULL" in psram_all, "PSRAM allocator must check nullptr")
        self.assertIn("MALLOC_CAP_SPIRAM", psram_all, "PSRAM allocator must use MALLOC_CAP_SPIRAM")

        bus_h = self.require_file(CUSTOM_FW_DIR / "include" / "bus_manager.h", "include/bus_manager.h")
        bus_cpp = self.require_file(CUSTOM_FW_DIR / "src" / "core" / "bus_manager.cpp", "src/core/bus_manager.cpp")
        bus_all = bus_h + "\n" + bus_cpp
        for tok in ("SemaphoreHandle_t", "xSemaphoreTake", "xSemaphoreGive"):
            self.assertIn(tok, bus_all, f"BusManager missing FreeRTOS mutex primitive '{tok}'")

    def test_e6_t2_web_ui_lifecycle_static_rules(self) -> None:
        hdr = self.require_file(
            CUSTOM_FW_DIR / "include" / "ui" / "web_ui_lifecycle.h",
            "include/ui/web_ui_lifecycle.h",
        )
        src = self.require_file(
            CUSTOM_FW_DIR / "src" / "ui" / "web_ui_lifecycle.cpp",
            "src/ui/web_ui_lifecycle.cpp",
        )
        combined = hdr + "\n" + src
        for tok in (
            "init(",
            "requestEnable(",
            "requestDisable(",
            "onClientCountChanged(",
            "tick(",
            "isActive(",
            "FROM_DISPLAY_MENU",
            "FROM_SERIAL_CLI",
        ):
            self.assertIn(tok, combined, f"WebUiLifecycle missing required contract token '{tok}'")


class Tier2DocIntegrityTests(BaseE2ETest):
    TIER = 2
    AREA = "E7"

    def test_e7_t2_vendor_lock_sha_integrity(self) -> None:
        lock_txt = self.require_file(WORKSPACE_ROOT / "vendor" / "LOCK.txt", "vendor/LOCK.txt")
        lines = [ln.strip() for ln in lock_txt.splitlines() if ln.strip()]
        self.assertGreater(len(lines), 0, "vendor/LOCK.txt is empty")
        mismatches: List[str] = []
        for ln in lines:
            parts = ln.split()
            self.assertEqual(len(parts), 2, f"Malformed vendor/LOCK.txt line: {ln}")
            expected_sha, name = parts
            repo = WORKSPACE_ROOT / "vendor" / name
            self.require_dir(repo, f"vendor/{name}")
            proc = subprocess.run(
                ["git", "-C", str(repo), "rev-parse", "HEAD"],
                capture_output=True,
                text=True,
                timeout=15,
            )
            self.assertEqual(proc.returncode, 0, f"git rev-parse failed for vendor/{name}")
            actual_sha = proc.stdout.strip()
            if actual_sha != expected_sha:
                mismatches.append(f"{name}: expected {expected_sha}, got {actual_sha}")
        self.assertEqual(mismatches, [], f"vendor/LOCK.txt SHA mismatch: {mismatches}")

    def test_e7_t2_analysis_report_covers_all_11_repos(self) -> None:
        doc = self.require_file(CUSTOM_FW_DIR / "ANALYSIS_REPORT.md", "ANALYSIS_REPORT.md").lower()
        ref_dir = self.require_dir(WORKSPACE_ROOT / "reference", "reference")
        repos = [d.name for d in sorted(ref_dir.iterdir()) if d.is_dir()]
        self.assertGreaterEqual(len(repos), 14, f"Expected >= 14 reference repos, found {len(repos)}")
        missing = [name for name in repos if name.lower() not in doc]
        self.assertEqual(missing, [], f"ANALYSIS_REPORT.md omits reference repos: {missing}")

    def test_e7_t2_readme_commands_match_pio_envs(self) -> None:
        readme = self.require_file(CUSTOM_FW_DIR / "README.md", "README.md")
        self.assertIn("pio run", readme)
        self.assertIn("upload", readme)
        self.assertIn("uploadfs", readme)
        self.assertIn("esp32s3_n16r8", readme)

    def test_e7_t2_readme_documents_all_webui_lifecycle_rules(self) -> None:
        readme = self.require_file(CUSTOM_FW_DIR / "README.md", "README.md").lower()
        self.assertRegex(readme, r"display.*off|auto.?off", "README missing display-connected Web UI auto-OFF rule")
        self.assertRegex(readme, r"display\s+menu", "README missing Display Menu Web UI activation rule")
        self.assertRegex(readme, r"serial\s+cli", "README missing headless Serial CLI Web UI activation rule")
        self.assertRegex(readme, r"0\s+client|no\s+.*client|zero\s+client", "README missing zero-client auto-OFF rule")

    def test_e7_t2_no_stray_binaries_or_hardcoded_secrets(self) -> None:
        if CUSTOM_FW_DIR.is_dir():
            excluded_dirs = {".git", ".pio", "builds", "reference", "vendor", "data"}
            stray_bins: List[str] = []
            for walk_root, dirs, filenames in os.walk(CUSTOM_FW_DIR):
                dirs[:] = [d for d in dirs if d not in excluded_dirs]
                for fname in filenames:
                    if pathlib.Path(fname).suffix.lower() in (".bin", ".elf"):
                        p = pathlib.Path(walk_root) / fname
                        stray_bins.append(p.relative_to(CUSTOM_FW_DIR).as_posix())
            self.assertEqual(stray_bins, [], f"Stray compiled binaries in repo root: {stray_bins}")

        files = self.list_custom_source_files()
        secret_re = re.compile(r"BEGIN\s+(?:RSA\s+)?PRIVATE\s+KEY|AIza[0-9A-Za-z_-]{35}|ghp_[0-9A-Za-z]{36}")
        hits: List[str] = []
        for p in files:
            txt = p.read_text(encoding="utf-8", errors="replace")
            if secret_re.search(txt):
                hits.append(p.relative_to(CUSTOM_FW_DIR).as_posix())
        self.assertEqual(hits, [], f"Potential hardcoded secret detected: {hits}")


# ==============================================================================
# TIER 3 — Pairwise Cross-Feature Combination Tests (7 tests)
# ==============================================================================


class Tier3PairwiseTests(BaseE2ETest):
    TIER = 3
    AREA = "PAIRWISE"

    def test_t3_e1_e2_usb_mode_excludes_pins_19_20(self) -> None:
        _, resolved = self.parse_platformio_ini()
        flags = resolved.get("env:esp32s3_n16r8", {}).get("build_flags", "")
        self.assertRegex(flags, r"-DARDUINO_USB_MODE=1\b")
        pins_txt = self.require_file(CUSTOM_FW_DIR / "include" / "pins.h", "include/pins.h")
        literals, _ = extract_pin_definitions(pins_txt)
        bad = {k: v for k, v in literals.items() if v in (19, 20)}
        self.assertEqual(bad, {}, f"ARDUINO_USB_MODE=1 active but GPIO 19/20 assigned in pins.h: {bad}")

    def test_t3_e1_e2_qio_opi_excludes_flash_psram_pins(self) -> None:
        _, resolved = self.parse_platformio_ini()
        env = resolved.get("env:esp32s3_n16r8", {})
        self.assertEqual(env.get("board_build.arduino.memory_type", "").strip(), "qio_opi")
        self.assertRegex(env.get("build_flags", ""), r"-DBOARD_HAS_PSRAM")
        pins_txt = self.require_file(CUSTOM_FW_DIR / "include" / "pins.h", "include/pins.h")
        literals, _ = extract_pin_definitions(pins_txt)
        bad = {k: v for k, v in literals.items() if v in set(range(26, 33)) | {35, 36, 37}}
        self.assertEqual(bad, {}, f"qio_opi active but Flash/PSRAM pins assigned in pins.h: {bad}")

    def test_t3_e1_e6_enabled_modules_have_deps(self) -> None:
        _, resolved = self.parse_platformio_ini()
        env = resolved.get("env:esp32s3_n16r8", {})
        deps_blob = (env.get("lib_deps", "") + "\n" + env.get("lib_extra_dirs", "")).lower()
        cfg_h = strip_c_comments(self.require_file(CUSTOM_FW_DIR / "include" / "config.h", "include/config.h"))

        expected_dep_hints = {
            "ENABLE_MODULE_PORTAL": ("espasyncwebserver", "asynctcp"),
            "ENABLE_MODULE_BLE": ("nimble",),
            "ENABLE_MODULE_NRF24": ("rf24",),
            "ENABLE_MODULE_IR": ("irremoteesp8266",),
            "ENABLE_MODULE_NFC": ("pn532",),
        }
        pn532_internal = (CUSTOM_FW_DIR / "include" / "drivers" / "pn532_driver.h").is_file() and (
            CUSTOM_FW_DIR / "src" / "drivers" / "pn532_driver.cpp"
        ).is_file()
        for flag, hints in expected_dep_hints.items():
            m = re.search(rf"#\s*define\s+{flag}\s+(\d+)", cfg_h)
            if m and int(m.group(1)) != 0:
                if flag == "ENABLE_MODULE_NFC" and pn532_internal:
                    continue
                for h in hints:
                    self.assertIn(
                        h,
                        deps_blob,
                        f"{flag} is enabled in config.h but '{h}' is missing from platformio.ini lib_deps",
                    )

    def test_t3_e2_e7_pins_header_consistent_with_readme(self) -> None:
        pins_txt = self.require_file(CUSTOM_FW_DIR / "include" / "pins.h", "include/pins.h")
        readme = self.require_file(CUSTOM_FW_DIR / "README.md", "README.md")
        literals, _ = extract_pin_definitions(pins_txt)
        active_gpios = sorted({v for v in literals.values() if v >= 0})
        self.assertGreater(len(active_gpios), 0, "No active GPIOs found in include/pins.h")
        missing = [g for g in active_gpios if not re.search(rf"\b{g}\b", readme)]
        self.assertEqual(
            missing,
            [],
            f"Active GPIOs in include/pins.h missing from README.md pinout table: {missing}",
        )

    def test_t3_e1_e7_pio_envs_consistent_with_readme(self) -> None:
        cp, _ = self.parse_platformio_ini()
        readme = self.require_file(CUSTOM_FW_DIR / "README.md", "README.md")
        self.assertIn("env:esp32s3_n16r8", cp.sections())
        self.assertIn("esp32s3_n16r8", readme, "README.md must reference platformio.ini env 'esp32s3_n16r8'")

    def test_t3_e5_e6_webui_lifecycle_integrated_across_ui(self) -> None:
        targets = {
            "display_menu": CUSTOM_FW_DIR / "src" / "ui" / "display_menu.cpp",
            "serial_cli": CUSTOM_FW_DIR / "src" / "ui" / "serial_cli.cpp",
            "web_ui_server": CUSTOM_FW_DIR / "src" / "ui" / "web_ui_server.cpp",
            "main": CUSTOM_FW_DIR / "src" / "main.cpp",
        }
        for label, path in targets.items():
            txt = self.require_file(path, label)
            has_ref = (
                "WebUiLifecycle" in txt
                or "web_ui_lifecycle" in txt
                or "requestEnable" in txt
                or "onClientCountChanged" in txt
            )
            self.assertTrue(has_ref, f"{label} ({path.name}) does not integrate WebUiLifecycle")

    def test_t3_e3_e4_config_manager_wired_to_module_registry(self) -> None:
        cfg_h = self.require_file(CUSTOM_FW_DIR / "include" / "config_manager.h", "include/config_manager.h")
        reg_h = self.require_file(CUSTOM_FW_DIR / "include" / "module_registry.h", "include/module_registry.h")
        main_cpp = self.require_file(CUSTOM_FW_DIR / "src" / "main.cpp", "src/main.cpp")
        menu_cpp = self.require_file(CUSTOM_FW_DIR / "src" / "ui" / "display_menu.cpp", "src/ui/display_menu.cpp")
        cli_cpp = self.require_file(CUSTOM_FW_DIR / "src" / "ui" / "serial_cli.cpp", "src/ui/serial_cli.cpp")

        self.assertIn("ConfigManager", cfg_h)
        self.assertIn("ModuleRegistry", reg_h)
        self.assertIn("ConfigManager", main_cpp + cfg_h)
        self.assertIn("ModuleRegistry", main_cpp + menu_cpp + cli_cpp)
        for ui_label, ui_txt in (("display_menu", menu_cpp), ("serial_cli", cli_cpp)):
            self.assertTrue(
                "ModuleRegistry" in ui_txt or "isConnected" in ui_txt or "getVisible" in ui_txt,
                f"{ui_label} must query ModuleRegistry for dynamic connected+enabled features",
            )


# ==============================================================================
# TIER 4 — End-to-End Orchestration & Suite Gate (4 tests)
# ==============================================================================


class Tier4EndToEndTests(BaseE2ETest):
    TIER = 4
    AREA = "E2E"

    @unittest.skipIf(SKIP_PIO, "--skip-pio enabled")
    def test_t4_s5a_pio_test_native(self) -> None:
        self.require_file(CUSTOM_FW_DIR / "platformio.ini", "platformio.ini")
        pio = find_pio_executable()
        proc = subprocess.run(
            [pio, "test", "-d", str(CUSTOM_FW_DIR), "-e", "native", "-v"],
            capture_output=True,
            text=True,
            timeout=300,
        )
        output = proc.stdout + "\n" + proc.stderr
        self.assertEqual(proc.returncode, 0, f"pio test -e native failed (rc={proc.returncode}):\n{output[-3000:]}")
        self.assertRegex(output, r"\bPASSED\b", f"Expected PASSED summary in pio test output:\n{output[-2000:]}")

    @unittest.skipIf(SKIP_PIO, "--skip-pio enabled")
    def test_t4_s5b_pio_run_esp32s3_n16r8(self) -> None:
        self.require_file(CUSTOM_FW_DIR / "platformio.ini", "platformio.ini")
        pio = find_pio_executable()
        proc = subprocess.run(
            [pio, "run", "-d", str(CUSTOM_FW_DIR), "-e", "esp32s3_n16r8"],
            capture_output=True,
            text=True,
            timeout=600,
        )
        output = proc.stdout + "\n" + proc.stderr
        self.assertEqual(proc.returncode, 0, f"pio run -e esp32s3_n16r8 failed:\n{output[-3000:]}")
        fw_bin = CUSTOM_FW_DIR / ".pio" / "build" / "esp32s3_n16r8" / "firmware.bin"
        self.assertTrue(fw_bin.is_file() and fw_bin.stat().st_size > 0, f"Missing built firmware.bin: {fw_bin}")
        self.assertRegex(output, r"RAM:\s*\[", "Missing RAM footprint summary in pio run output")
        self.assertRegex(output, r"Flash:\s*\[", "Missing Flash footprint summary in pio run output")

    def test_t4_s5c_end_to_end_deliverable_gate(self) -> None:
        required_files = [
            CUSTOM_FW_DIR / "ANALYSIS_REPORT.md",
            CUSTOM_FW_DIR / "README.md",
            CUSTOM_FW_DIR / "platformio.ini",
            CUSTOM_FW_DIR / "partitions.csv",
            CUSTOM_FW_DIR / "include" / "pins.h",
            CUSTOM_FW_DIR / "include" / "config.h",
            CUSTOM_FW_DIR / "include" / "module_interface.h",
            CUSTOM_FW_DIR / "include" / "pin_guardrails.h",
            CUSTOM_FW_DIR / "include" / "config_manager.h",
            CUSTOM_FW_DIR / "include" / "bus_manager.h",
            CUSTOM_FW_DIR / "include" / "psram_allocator.h",
            CUSTOM_FW_DIR / "include" / "boot_diagnostics.h",
            CUSTOM_FW_DIR / "include" / "module_registry.h",
            CUSTOM_FW_DIR / "include" / "ui" / "web_ui_lifecycle.h",
            CUSTOM_FW_DIR / "include" / "ui" / "display_menu.h",
            CUSTOM_FW_DIR / "include" / "ui" / "serial_cli.h",
            CUSTOM_FW_DIR / "include" / "ui" / "web_ui_server.h",
            CUSTOM_FW_DIR / "src" / "main.cpp",
        ]
        for drv in DRIVER_NAMES:
            required_files.append(CUSTOM_FW_DIR / "include" / "drivers" / f"{drv}_driver.h")
            required_files.append(CUSTOM_FW_DIR / "src" / "drivers" / f"{drv}_driver.cpp")
        for mod in MODULE_NAMES:
            required_files.append(CUSTOM_FW_DIR / "include" / "modules" / f"{mod}_module.h")
            required_files.append(CUSTOM_FW_DIR / "src" / "modules" / f"{mod}_module.cpp")

        missing = [p.relative_to(CUSTOM_FW_DIR).as_posix() for p in required_files if not p.is_file()]
        self.assertEqual(missing, [], f"Missing required BOBO-S3 deliverables: {missing}")

    def test_t4_s5d_combined_test_threshold_audit(self) -> None:
        suite_dir = self.require_dir(CUSTOM_FW_DIR / "test" / "test_e2e_suite", "test_e2e_suite")
        cpp_files = sorted(suite_dir.glob("*.cpp"))
        self.assertGreaterEqual(len(cpp_files), 5, "Expected >= 5 C++ test translation units in test_e2e_suite/")

        unity_counts: Dict[str, int] = {f"E{i}": 0 for i in range(1, 8)}
        unity_t3 = 0
        unity_t4 = 0
        unity_total = 0

        for cpp in cpp_files:
            txt = strip_c_comments(cpp.read_text(encoding="utf-8", errors="replace"))
            run_tests = re.findall(r"\bRUN_TEST\s*\(\s*([A-Za-z0-9_]+)\s*\)", txt)
            unity_total += len(run_tests)
            for name in run_tests:
                m_area = re.match(r"test_(e[1-7])_t([12])_", name)
                if m_area:
                    unity_counts[m_area.group(1).upper()] += 1
                elif name.startswith("test_t3_"):
                    unity_t3 += 1
                elif name.startswith("test_t4_"):
                    unity_t4 += 1

        # Count Python tests defined in this file
        py_classes_t1_t2 = (
            Tier1ConfigTests,
            Tier1PinGuardrailTests,
            Tier1ModuleContractTests,
            Tier1WorkspaceDocTests,
            Tier2ConfigBoundaryTests,
            Tier2PinBoundaryTests,
            Tier2CodeDisciplineTests,
            Tier2DocIntegrityTests,
        )
        py_t1: Dict[str, int] = {f"E{i}": 0 for i in range(1, 8)}
        py_t2: Dict[str, int] = {f"E{i}": 0 for i in range(1, 8)}
        py_total = 0
        for cls in py_classes_t1_t2:
            methods = [m for m in dir(cls) if m.startswith("test_")]
            py_total += len(methods)
            if cls.TIER == 1:
                py_t1[cls.AREA] += len(methods)
            else:
                py_t2[cls.AREA] += len(methods)

        py_t3 = len([m for m in dir(Tier3PairwiseTests) if m.startswith("test_")])
        py_t4 = len([m for m in dir(Tier4EndToEndTests) if m.startswith("test_")])
        py_total += py_t3 + py_t4

        # Check Unity E2-E5 per-tier balance (13/12/12/12 -> >=5 T1 and >=5 T2)
        unity_t1: Dict[str, int] = {f"E{i}": 0 for i in range(1, 8)}
        unity_t2: Dict[str, int] = {f"E{i}": 0 for i in range(1, 8)}
        for cpp in cpp_files:
            txt = strip_c_comments(cpp.read_text(encoding="utf-8", errors="replace"))
            for name in re.findall(r"\bRUN_TEST\s*\(\s*([A-Za-z0-9_]+)\s*\)", txt):
                m_area = re.match(r"test_(e[1-7])_t([12])_", name)
                if m_area:
                    area = m_area.group(1).upper()
                    if m_area.group(2) == "1":
                        unity_t1[area] += 1
                    else:
                        unity_t2[area] += 1

        for area in (f"E{i}" for i in range(1, 8)):
            t1_sum = py_t1[area] + unity_t1[area]
            t2_sum = py_t2[area] + unity_t2[area]
            self.assertGreaterEqual(t1_sum, 5, f"{area} Tier 1 count {t1_sum} < 5")
            self.assertGreaterEqual(t2_sum, 5, f"{area} Tier 2 count {t2_sum} < 5")

        self.assertGreaterEqual(py_t3 + unity_t3, 7, f"Tier 3 total {py_t3 + unity_t3} < 7")
        self.assertGreaterEqual(unity_t4, 5, f"Tier 4 C++ scenarios {unity_t4} < 5")
        self.assertGreaterEqual(py_total + unity_total, 82, f"Combined tests {py_total + unity_total} < 82")


ALL_TEST_CLASSES = [
    Tier1ConfigTests,
    Tier1PinGuardrailTests,
    Tier1ModuleContractTests,
    Tier1WorkspaceDocTests,
    Tier2ConfigBoundaryTests,
    Tier2PinBoundaryTests,
    Tier2CodeDisciplineTests,
    Tier2DocIntegrityTests,
    Tier3PairwiseTests,
    Tier4EndToEndTests,
]


def parse_tiers_arg(raw: str) -> Set[int]:
    s = raw.strip().lower()
    if s == "all":
        return {1, 2, 3, 4}
    tiers: Set[int] = set()
    for part in s.split(","):
        p = part.strip()
        if not p:
            continue
        if p not in ("1", "2", "3", "4"):
            raise ValueError(f"Invalid tier '{p}'. Allowed values: 1, 2, 3, 4, or all.")
        tiers.add(int(p))
    if not tiers:
        raise ValueError("No valid tiers selected.")
    return tiers


def main(argv: Optional[List[str]] = None) -> int:
    global SKIP_PIO

    parser = argparse.ArgumentParser(
        description="BOBO-S3 4-Tier E2E Verification Suite (Python stdlib unittest)"
    )
    parser.add_argument(
        "--tiers",
        default="1,2,3,4",
        help="Comma-separated tiers to run (e.g. '1,2,3,4' or 'all'). Default: 1,2,3,4",
    )
    parser.add_argument(
        "--skip-pio",
        action="store_true",
        help="Skip PlatformIO subprocess tests (pio test / pio run) in Tier 4.",
    )
    args, remaining = parser.parse_known_args(argv)

    try:
        selected_tiers = parse_tiers_arg(args.tiers)
    except ValueError as exc:
        parser.error(str(exc))

    SKIP_PIO = bool(args.skip_pio)

    # Apply skipIf dynamically since decorator evaluated at import time
    if SKIP_PIO:
        for method_name in ("test_t4_s5a_pio_test_native", "test_t4_s5b_pio_run_esp32s3_n16r8"):
            fn = getattr(Tier4EndToEndTests, method_name)
            setattr(Tier4EndToEndTests, method_name, unittest.skip("--skip-pio enabled")(fn))

    loader = unittest.TestLoader()
    suite = unittest.TestSuite()
    for cls in ALL_TEST_CLASSES:
        if cls.TIER in selected_tiers:
            suite.addTests(loader.loadTestsFromTestCase(cls))

    # Support optional -k / -v / -q unittest flags passed alongside --tiers / --skip-pio
    verbosity = 2
    for tok in remaining:
        if tok in ("-q", "--quiet"):
            verbosity = 1
        elif tok in ("-v", "--verbose"):
            verbosity = 2

    runner = unittest.TextTestRunner(verbosity=verbosity)
    result = runner.run(suite)
    return 0 if result.wasSuccessful() else 1


if __name__ == "__main__":
    sys.exit(main())
