# Sentinel-S3 Firmware (`ESP32-S3-WROOM-1 N16R8`)

**Sentinel-S3** is a modular multi-protocol wireless, RF, infrared, NFC, USB BadUSB, and GPS diagnostics firmware purpose-built from the ground up for the **ESP32-S3-WROOM-1 N16R8** (`16 MB QIO Flash`, `8 MB Octal OPI PSRAM`, Native USB OTG CDC).

---

## 1. Architecture Summary

Sentinel-S3 follows a layered C++17 architecture with FreeRTOS dual-core task isolation, mutex-protected peripheral buses, and strict compile-time/runtime hardware guardrails:

- **Core 1 (`APP_CPU`) — Hardware HAL, Modules & Local UI (`src/main.cpp`):**
  - Runs `ConfigManager` (NVS namespace `sentinel_cfg` with `<=15`-char keys + LittleFS `/config.json`), `BusManager` (FreeRTOS mutexes + non-blocking 9-clock I2C0 recovery), `PsramAllocator` (`psramFound()` + `MALLOC_CAP_SPIRAM` with DRAM fallback), `BootDiagnostics`, and `ModuleRegistry`.
  - Hosts all 10 hardware drivers (`StorageDriver`, `DisplayDriver`, `InputDriver`, `LedDriver`, `Rf24Driver`, `Cc1101Driver`, `Pn532Driver`, `IrDriver`, `GpsDriver`, `UsbHidDriver`) and 9 protocol modules (`wifi`, `portal`, `ble`, `nrf24`, `subghz`, `ir`, `nfc`, `usbhid`, `gps`).
  - Drives `DisplayMenu` (OLED `U8g2` / SPI TFT `LovyanGFX`), `MascotAnimator` (Senti 64×48 Cyber-Owl), and non-blocking `SerialCli` over Native USB CDC (`HWCDCSerial`).
- **Core 0 (`PRO_CPU`) — Network & Async Web UI (`WebUiServer`):**
  - Runs `ESPAsyncWebServer` + `AsyncWebSocket("/ws")` + `AsyncTCP` (`CONFIG_ASYNC_TCP_RUNNING_CORE=0`), synchronized across cores via `WebUiLifecycle` and a shared FreeRTOS state mutex.
- **Dynamic Capability Exposure:**
  - `ModuleRegistry::getVisibleModules()` surfaces **only** modules that are both hardware-connected (`isConnected()`) and enabled (`isEnabled()`), dynamically populating `DisplayMenu`, `SerialCli`, and `WebUiServer`.

---

## 2. ESP32-S3-WROOM-1 N16R8 Pinout & Guardrails

![Sentinel-S3 Hardware Wiring Diagram](docs/sentinel_s3_wiring_diagram.png)

Every active GPIO in [`include/pins.h`](include/pins.h) (26 active GPIOs + 7 optional unassigned `-1` signals) obeys ESP32-S3-WROOM-1 N16R8 `qio_opi` hardware guardrails enforced by `PinGuardrails`:

| Signal | GPIO | Bus / Peripheral | Role | Notes |
|---|---|---|---|---|
| `SPI2_MOSI` | `11` | `SPI2 (FSPI)` | `SPI_MOSI` | High-speed display & microSD bus |
| `SPI2_SCK` | `12` | `SPI2 (FSPI)` | `SPI_SCK` | High-speed display & microSD clock |
| `SPI2_MISO` | `13` | `SPI2 (FSPI)` | `SPI_MISO` | High-speed display & microSD MISO |
| `TFT_CS` | `10` | `SPI2 (FSPI)` | `OUTPUT_CS` | SPI TFT chip select (pre-deselected HIGH) |
| `TFT_DC` | `7` | `SPI2` / TFT | `OUTPUT_SIGNAL` | SPI TFT Data/Command |
| `TFT_RST` | `6` | `SPI2` / TFT | `OUTPUT_SIGNAL` | SPI TFT hardware reset |
| `TFT_BL` | `38` | `LEDC` PWM | `OUTPUT_PWM` | SPI TFT backlight PWM |
| `SD_CS` | `4` | `SPI2 (FSPI)` | `OUTPUT_CS` | MicroSD (`SdFat`) chip select |
| `TOUCH_CS` | `-1` | `SPI2 (FSPI)` | `OUTPUT_CS` | Optional SPI touch CS (unassigned by default) |
| `SPI3_MISO` | `39` | `SPI3 (HSPI)` | `SPI_MISO` | Isolated RF bus MISO |
| `SPI3_SCK` | `40` | `SPI3 (HSPI)` | `SPI_SCK` | Isolated RF bus SCK |
| `SPI3_MOSI` | `41` | `SPI3 (HSPI)` | `SPI_MOSI` | Isolated RF bus MOSI |
| `CC1101_CS` | `42` | `SPI3 (HSPI)` | `OUTPUT_CS` | CC1101 Sub-GHz CS (`RadioLib`) |
| `CC1101_GDO0` | `14` | CC1101 | `INPUT_IRQ` | Sub-GHz TX/RX sync IRQ |
| `CC1101_GDO2` | `-1` | CC1101 | `INPUT_IRQ` | Optional CC1101 GDO2 IRQ (unassigned by default) |
| `NRF24_CSN` | `47` | `SPI3 (HSPI)` | `OUTPUT_CS` | nRF24L01+ chip select (`RF24`) |
| `NRF24_CE` | `16` | nRF24L01+ | `OUTPUT_SIGNAL` | nRF24L01+ chip enable (LOW pre-init) |
| `I2C0_SDA` | `8` | `I2C0 (Wire)` | `I2C_SDA` | OLED (`0x3C`/`0x3D`) + PN532 (`0x24`) |
| `I2C0_SCL` | `9` | `I2C0 (Wire)` | `I2C_SCL` | Supports non-blocking 9-clock recovery |
| `GPS_TX` | `17` | `UART1 (Serial1)` | `UART_TX` | ESP32-S3 TX → GPS RX |
| `GPS_RX` | `18` | `UART1 (Serial1)` | `UART_RX` | ESP32-S3 RX ← GPS TX |
| `IR_RX` | `1` | `RMT` | `RMT_RX` | 38 kHz IR demodulator input |
| `IR_TX` | `2` | `RMT` | `RMT_TX` | IR LED carrier output |
| `RGB_LED` | `48` | `RMT` (`FastLED`) | `OUTPUT_LED` | Onboard DevKitC-1 WS2812 RGB LED |
| `BAT_ADC` | `5` | `ADC1_CH4` | `ADC1` | Battery divider sense (Wi-Fi safe ADC1) |
| `BTN_SEL` | `0` | Input (`Button2`) | `INPUT_BUTTON` | KY-040 `SW` + `BOOT` pin (post-boot active-LOW input; single=SELECT, 2x/hold=BACK) |
| `BTN_UP` / `BTN_DOWN` | `-1` | Input (`Button2`) | `INPUT_BUTTON` | Optional discrete directional buttons (unassigned by default) |
| `ENC_A` / `ENC_B` | `15` / `21` | `PCNT` (`ESP32Encoder`) | `INPUT_BUTTON` | KY-040 rotary encoder `CLK` (`15`) & `DT` (`21`) for full 1-knob navigation |
| `NFC_SPI_CS` / `IRQ` / `RST` | `-1` | `SPI` / IRQ | Optional NFC | Optional PN532 SPI fallback pins |

### Blocked / Reserved N16R8 GPIOs (`PinGuardrails`)
- **GPIO `26–32`**: Internal Quad SPI Flash (never assign)
- **GPIO `35–37`**: Internal Octal OPI PSRAM (never assign)
- **GPIO `33–34`**: PSRAM-adjacent pins blocked on N16R8
- **GPIO `22–25`**: Non-bonded / non-existent on ESP32-S3
- **GPIO `19–20`**: Reserved for Native USB OTG `D-`/`D+` (`ARDUINO_USB_MODE=1`)
- **GPIO `3, 45, 46`**: Sensitive strapping pins (`VDD_SPI` / boot mode / JTAG)
- **GPIO `0`**: Permitted **only** for `INPUT_BUTTON` (`BTN_SEL` / KY-040 `SW`), never outputs or bus signals

### KY-040 Single-Knob Navigation (`CLK = GPIO 15`, `DT = GPIO 21`, `SW = GPIO 0`, `+ = 3.3V`)
No extra directional buttons are required — the KY-040 rotary encoder handles every menu and setting:
- **Rotate CW / CCW:** Move Down / Up through menus, Senti scenarios, modules, or GPIO numbers (`-1..48`)
- **Single Click (`SW`):** Select / Open / Trigger action / Toggle module / Save pin
- **Double Click (`SW`) or Hold (`SW` ≥ `0.65 s`):** Go **Back** / Return Home

---

## 3. Configurable Settings & Web UI Lifecycle Rules (R5)

Runtime settings are persisted in both NVS (`sentinel_cfg`) and LittleFS (`/config.json`) via `ConfigManager` and can be modified from the Display Menu, Serial CLI (`pin set`, `mod enable`, `save`), or Web UI (`/api/pins`, `/api/module/toggle`):
- **Pin assignments** (`PinConfig`, 33 signals validated by `PinGuardrails`)
- **Module enable flags** (`wifi`, `portal`, `ble`, `nrf24`, `subghz`, `ir`, `nfc`, `usbhid`, `gps`, `webui`, `display`)
- **Compile-time guards** in [`include/config.h`](include/config.h) (`ENABLE_MODULE_*`)
- **`i2cFreqHz`** (`100000` Hz default, configurable `10 kHz–1 MHz`) and **`webUiIdleOffMs`** (`60000` ms default)

### Strict Web UI Lifecycle Governance
1. **Display Connected → Auto-OFF at Boot:** When `DisplayDriver::isConnected() == true`, the Web UI boots **OFF** (`WebUiLifecycle::isActive() == false`).
2. **Display Menu Activation:** When a display is connected, the Web UI can be enabled **only** from the **Display Menu** (`WebUiTriggerSource::FROM_DISPLAY_MENU`); Serial CLI and automatic system triggers are rejected.
3. **Headless Serial CLI Activation:** When no display is connected (`DisplayDriver::isConnected() == false`), the Web UI boots OFF and can be toggled ON/OFF **only** via the **Serial CLI** (`webui on` / `webui off`, `WebUiTriggerSource::FROM_SERIAL_CLI`).
4. **0 Clients Auto-OFF:** `WebUiServer` tracks active WebSocket `/ws` clients and recent HTTP sessions via `WebUiLifecycle::onClientCountChanged()` and `tick(nowMs)`. When active clients drop to `0` (or remain at `0` past the idle timeout), the Web UI automatically stops (`auto-OFF`), closes sockets, and shuts down the SoftAP if started by the Web UI.

### Flipper + Bruce Web UI Control Deck (`data/webui/index.html` + `PROGMEM` Fallback)
When active (via Display Menu or headless Serial CLI), `WebUiServer` serves a self-contained Flipper Zero & Bruce-inspired dashboard (`Sentinel Cyan`, `Flipper Orange #ff8200`, and `Bruce Green #02de02` themes) across six workspaces:
- **Cockpit (Virtual OLED + Interactive D-Pad):** Renders Senti's live 64×48 1-bit XBM animations via `/api/mascot/atlas` + `/ws` telemetry, toggles to **Mirror Screen** mode (`GET /api/screen` / `DisplayScreenSnapshot`), and provides a clickable + keyboard-bound D-Pad (`UP`, `DOWN`, `LEFT/BACK`, `RIGHT/OK`, `SELECT`, `LONG` via `POST /api/nav`) driving `DisplayMenu::injectEvent()` remotely alongside PSRAM/Heap/Battery/Bus telemetry and zero-client auto-OFF status.
- **Modules:** Live control cards for connected and enabled hardware modules (`POST /api/module/action`), inline module CLI command runner, and persistent Enable/Disable switchboard (`POST /api/module/toggle`).
- **Senti Studio:** Real-time 64×48 pixel-art showcase playing all 13 Senti scenarios smoothly on `<canvas>` with one-click device playback (`POST /api/mascot/play`), Auto Mode trigger, and custom video/GIF converter reference.
- **File Manager (Bruce-Style):** Dual-drive explorer for **LittleFS** and **MicroSD** (`/api/fs/info`, `/api/fs/list`, `/api/fs/read`, `/api/fs/write`, `/api/fs/mkdir`, `/api/fs/delete`, multipart `/api/fs/upload`, and `/api/fs/run` executing `.ir` files via `ir` or `.txt`/`.ds` DuckyScripts via `usbhid`, with `..` path traversal protection) plus a modal code editor (`Save` & `Save & Run`).
- **Terminal:** Interactive `sentinel>` Web Serial CLI console (`POST /api/cli`) with command history (`ArrowUp`/`ArrowDown`) and quick command chips.
- **Pinout & System:** Interactive 33-pin N16R8 configurator guarded by `PinGuardrails` (`POST /api/pins`), Reset Defaults, and deferred system reboot (`POST /api/system/reboot`).

---

## 4. Build, Flash & Verification Commands

### Build Firmware (`esp32s3_n16r8`) & Run Host Tests (`native`)
```bash
# Run host unit & integration tests (Unity on C++17)
pio test -d custom-firmware -e native -v

# Build ESP32-S3-WROOM-1 N16R8 firmware
pio run -d custom-firmware -e esp32s3_n16r8

# Run unified 4-tier verification suite
python custom-firmware/test/e2e_verify.py
```

### Flash Firmware & LittleFS Web UI Assets
```bash
# Flash firmware binary to ESP32-S3 N16R8
pio run -d custom-firmware -e esp32s3_n16r8 -t upload

# Upload LittleFS filesystem image (serves /webui/index.html; falls back to PROGMEM if omitted)
pio run -d custom-firmware -e esp32s3_n16r8 -t uploadfs

# Open Serial Monitor (115200 baud, Native USB CDC)
pio device monitor -d custom-firmware -e esp32s3_n16r8
```

### First-Boot Serial Monitor Verification Checklist
1. Verify `BootDiagnostics` banner prints `ESP32-S3`, `240 MHz`, `Flash: 16 MB`, `PSRAM: .../8192 KB free`, and `SPI2=OK SPI3=OK I2C0=OK`.
2. Run `status` and `modules` in Serial CLI (`sentinel>` prompt) to confirm connected vs. absent peripherals degrade gracefully without panics or `while (!Serial)` deadlocks.
3. On a headless board (no OLED/TFT), run `webui on`, connect to SoftAP `Sentinel-S3` (`sentinel1234`, `http://192.168.4.1/`), verify Web UI loads, then close the browser tab and confirm auto-OFF triggers when 0 clients remain.
4. If a display is attached, confirm `webui on` in Serial CLI is **rejected**, and verify toggling Web UI from `Menu -> Web UI` succeeds.
5. Run `pin set sdCs 35` and verify `PinGuardrails` rejects internal OPI PSRAM GPIO `35` without corrupting saved configuration.

---

## 5. Senti Mascot & Custom Character Pipeline

![Senti Cyber-Owl Animations](docs/senti_animations.gif)

**Senti** (the Sentinel Cyber-Owl) renders as crisp **64×48 1-bit U8g2 XBM (`PROGMEM`)** pixel art across **13 scenarios / 106 frames** (`BOOT_SPLASH`, `IDLE_CHILL`, `SCAN_WIFI`, `SCAN_BLE`, `RF_TX_SUBGHZ`, `IR_BLAST`, `NFC_READ`, `USB_HID`, `GPS_SEARCH`, `WEBUI_ONLINE`, `SUCCESS_HAPPY`, `SLEEP_LOWBAT`, `ALERT_ERROR`), driven by a non-blocking `millis()` `MascotAnimator` state machine. See [`MASCOT_SCENARIOS.md`](MASCOT_SCENARIOS.md) for the complete scenario matrix, FPS, and triggers, and [`docs/senti_storyboard.png`](docs/senti_storyboard.png) for the full frame strip.

To convert your own MP4/GIF/PNG animations into custom 64×48 `PROGMEM` XBM header arrays, use [`tools/video_to_mascot.py`](tools/video_to_mascot.py):
```bash
python custom-firmware/tools/video_to_mascot.py my_clip.mp4 \
  --scenario CUSTOM_OWL --fps 8 --max-frames 8 --auto-invert \
  -o custom-firmware/include/ui/custom_mascot.h
```
