# Sentinel-S3 Mascot Specification — **Senti** (Sentinel Cyber-Owl)

**Senti** is Sentinel-S3's original Flipper-Zero-style **64×48 1-bit pixel-art Sentinel Cyber-Owl** mascot. She lives in Flash `PROGMEM` as crisp U8g2 XBM frames (**LSB-first per byte, 8 bytes/row × 48 rows = 384 bytes/frame**) and is driven by a non-blocking `millis()` state machine (`MascotAnimator`) with zero `delay()` calls and zero per-frame dynamic allocations.

---

## 1. Visual Design & Format Specifications

- **Character Identity:** Plump cyber-owl perched on a cyber rail (`y = 44`), featuring a dark recessed cyber-visor with oversized expressive pixel eyes, tiny triangular beak, dual RF ear-antennas with glowing signal tips, sentinel diamond chest emblem, and animated wings/props.
- **Dimensions:** `64 × 48 px` (`MASCOT_WIDTH = 64`, `MASCOT_HEIGHT = 48`).
- **Encoding:** Standard U8g2 XBM (`drawXBMP(x, y, 64, 48, bitmap)`), horizontal row-major, LSB-first (`bit 0 = leftmost pixel`), `384` bytes/frame.
- **Total Flash Footprint:** `13` scenarios / `106` frames = **`40,704 bytes` (~39.75 KiB) in Flash `PROGMEM`**, **`0 bytes` heap/RAM** for frame buffers.
- **Generator Tool:** [`tools/generate_mascot_assets.py`](tools/generate_mascot_assets.py) generates [`include/ui/mascot_assets.h`](include/ui/mascot_assets.h) plus `senti_storyboard.png` and `senti_animations.gif` verification previews.

---

## 2. Scenario Matrix (13 Flipper-Style Scenarios)

| # | Enum (`MascotScenario`) | Frames | FPS | Mode | Bitmap Bytes | Trigger / System Condition | HUD `statusLine()` | Character Acting & Visual Direction |
|---|---|---|---|---|---|---|---|---|
| 0 | `BOOT_SPLASH` | 8 | 8 | One-shot | 3,072 | `MascotAnimator::init()` on firmware boot | `SENTI BOOT` | Dark sleep → visor power-on scanline sweep → one eye blinks open → both eyes wide → dual antenna lightning sparks → double wing salute + sparkles → settled `S3` sentinel salute. |
| 1 | `IDLE_CHILL` | 10 | 4 | Loop | 3,840 | Default resting state when idle, powered, and Web UI off | `SENTI IDLE` | Calm perch → gentle chest inhale → slow double-blink → curious glance left + left antenna twitch → center → glance right + right antenna twitch → cheerful mini wing bounce → exhale settle. |
| 2 | `SCAN_WIFI` | 8 | 8 | Loop | 3,072 | `triggerFromModule("wifi", true)` / `"portal"` | `WIFI SCAN` | Senti sweeps eyes left/up/right while 4-ring Wi-Fi radar arcs expand above a beacon tower and staggered packet dots stream into her RF ear-antennas. |
| 3 | `SCAN_BLE` | 8 | 8 | Loop | 3,072 | `triggerFromModule("ble", true)` | `BLE SCAN` | Senti waves her wing toward a pulsing diamond Bluetooth rune (`B`-rune with inverted peak flash), 3-stage concentric scan brackets, and hopping discovery pips. |
| 4 | `RF_TX_SUBGHZ` | 8 | 10 | Loop | 3,072 | `triggerFromModule("subghz", true)` / `"nrf24"` | `SUBGHZ TX` | Focused `> <` visor charging → twin antenna lightning tips → 4-stage concentric carrier waves firing left & right alongside a 5-bar bouncing spectrum crest. |
| 5 | `IR_BLAST` | 8 | 10 | Loop | 3,072 | `triggerFromModule("ir", true)` | `IR BLAST` | IR diode charge glint → kickback recoil → sharp laser cone → triple expanding `>` IR pulse chevrons → target impact sparkle & afterglow. |
| 6 | `NFC_READ` | 8 | 8 | Loop | 3,072 | `triggerFromModule("nfc", true)` / `"pn532"` | `NFC READ` | Smartcard slides smoothly closer → 3-stage inductive coupling arcs → bright inverted UID flash → happy `^ -` wink + sparkle → smooth reset. |
| 7 | `USB_HID` | 8 | 10 | Loop | 3,072 | `triggerFromModule("usbhid", true)` / `"usb_hid"` | `USB HID` | Pixel shades with full diagonal glint sweep across lenses, rapid alternating wing typing, depressed key pulse, rising binary sparks & blinking `>_` terminal window. |
| 8 | `GPS_SEARCH` | 8 | 6 | Loop | 3,072 | `triggerFromModule("gps", true)` | `GPS SEARCH` | Senti looks skyward beside a tripod dish firing ping arcs as a GPS satellite traces a smooth parabolic orbit, sends a downlink beam to the horn, and locks with sparkles. |
| 9 | `WEBUI_ONLINE` | 8 | 8 | Loop | 3,072 | `setSystemState(..., true)` or `triggerFromModule("webui", true)` | `WEBUI LIVE` | Browser window with 5-bar animated equalizer telemetry, bidirectional data packets traveling back and forth along the antenna-to-browser wire, and a happy wink. |
| 10 | `SUCCESS_HAPPY` | 8 | 10 | One-shot | 3,072 | `setScenario(SUCCESS_HAPPY, true)` / `triggerFromModule("success", true)` | `SUCCESS!` | Anticipation squish → upward launch → soaring flap → peak jump with floating heart + 4 twinkling star bursts → descent → soft landing bounce → cheerful happy wink. |
| 11 | `SLEEP_LOWBAT` | 8 | 3 | Loop | 3,072 | `setSystemState(true, ...)` (low battery warning) | `LOW BATTERY` | 2-stage deep breathing slump on perch with drooped antennas, smooth `z → Z → Z` cascade floating diagonally upward, and blinking critical battery outline. |
| 12 | `ALERT_ERROR` | 8 | 8 | One-shot | 3,072 | `setScenario(ALERT_ERROR, true)` / `triggerFromModule("error", true)` | `ALERT!` | Startled hop → left/right brace shake → dual defensive shield invert flashes → pulsing `!` warning beacon and antenna alert strobe. |

---

## 3. State Machine & Priority Rules (`MascotAnimator`)

1. **Non-Blocking Timing (`animation-esp32` compliant):**
   - `MascotAnimator::update(uint32_t nowMs)` computes `uint32_t elapsed = nowMs - _lastFrameMs` (safe across 49.7-day `millis()` wraparound) against `1000u / meta.fps`.
   - Returns `true` only when a frame index or scenario transition occurred; `isDirty()` / `clearDirty()` tracks redraw necessity after `init()`, `setScenario()`, `triggerFromModule()`, or `setSystemState()`.
2. **Priority Hierarchy:**
   - **Active One-Shot** (`BOOT_SPLASH`, `SUCCESS_HAPPY`, `ALERT_ERROR`, or any scenario started with `oneShot = true`) plays cleanly through all frames, then transitions automatically to the fallback persistent scenario:
   - **Active Module** (`triggerFromModule(modId, true)`) takes precedence while an operation (`wifi`, `ble`, `subghz`, `nrf24`, `ir`, `nfc`, `usbhid`, `gps`) is active.
   - **Low Battery (`lowBat == true`)** selects `SLEEP_LOWBAT` when no module operation is active.
   - **Web UI Active (`webUiActive == true`)** selects `WEBUI_ONLINE` when powered and idle.
   - **Default Resting State** selects `IDLE_CHILL`.

---

## 4. Converting Custom MP4 / GIF / PNG Videos (`tools/video_to_mascot.py`)

Users can turn any custom MP4/MOV/WEBM video, animated GIF, or PNG image sequence into `64×48` 1-bit U8g2 XBM `PROGMEM` arrays:

```bash
# 1. Convert an MP4 video clip at 8 fps (auto-inverting light backgrounds)
python custom-firmware/tools/video_to_mascot.py my_clip.mp4 \
  --scenario CUSTOM_HACK --fps 8 --max-frames 8 --auto-invert \
  -o custom-firmware/include/ui/custom_mascot.h \
  --preview-png preview.png --preview-gif preview.gif

# 2. Convert an animated GIF with Bayer dithering
python custom-firmware/tools/video_to_mascot.py mascot.gif \
  --scenario SCAN_CUSTOM --fps 6 --dither bayer --threshold 120 \
  -o custom-firmware/include/ui/custom_mascot.h

# 3. Convert a folder of PNG frames with crisp thresholding
python custom-firmware/tools/video_to_mascot.py ./frames_dir/ \
  --scenario BOOT_CUSTOM --fps 10 --one-shot \
  -o custom-firmware/include/ui/custom_mascot.h
```

### Integrating a Generated Custom Scenario
1. Include the generated arrays (or paste them into `tools/generate_mascot_assets.py` / `include/ui/mascot_assets.h`).
2. Add an entry to `enum class MascotScenario` and `kMascotScenarios[]` with `{MascotScenario::..., "NAME", "HUD TEXT", 64, 48, frameCount, fps, oneShot, kMascot_<sym>_frames}`.
3. Trigger via `mascot.setScenario(MascotScenario::..., oneShot)` or `U8g2::drawXBMP(x, y, 64, 48, mascot.currentFrameBitmap())`.
